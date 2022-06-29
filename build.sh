#!/bin/zsh

# Parse command line

export BUILD_TYPE=debug
export LINK_TYPE=dynamic
TESTAPP=NO
LELGFX=YES
METAL=YES
export LEL_MODULES_ONLY=NO
ARCH=$(arch)

while [[ $# -gt 0 ]]; do
	key="$1"

	case $key in
		--release)
			export BUILD_TYPE=release
			shift
			;;
		--static)
			export LINK_TYPE=static
			shift
			;;
		--testapp)
			TESTAPP=YES
			shift
			;;
		--no-lelgfx)
			LELGFX=NO
			shift
			;;
		--no-metal)
			METAL=NO
			shift
			;;
		--modules-only)
			export LEL_MODULES_ONLY=YES
			shift
			;;
		*)
			>&2 echo "Unknown option '$1'"
			shift
			;;
	esac
done

echo Build type: $LINK_TYPE $BUILD_TYPE

if [ $LEL_MODULES_ONLY = YES ]; then
	echo Building modules only
fi

# Setup build directory

export BUILD_DIR=$(pwd)/build
cd $(dirname $0)
export LEL_DIR=$(pwd)
export CODE_DIR=$(pwd)/code

if ! [[ -d $BUILD_DIR ]]; then
	mkdir $BUILD_DIR
fi

if ! cd $BUILD_DIR; then
	>&2 echo Failed to create build directory
	exit 1
fi

# Setup compiler flags shared between all targets

CLANG_FLAGS=(-g -Wall -Wextra -pedantic -fvisibility=hidden -fobjc-arc)

if [ $BUILD_TYPE = release ]; then
	CLANG_FLAGS+=(-O3 -DNDEBUG)

	if ! [ $ARCH = x86_64 ]; then
		CLANG_FLAGS+=(-arch $ARCH -arch x86_64) # Build a universal binary in release mode
	fi
else
	CLANG_FLAGS+=(-O0 -DDEBUG=1 -fno-omit-frame-pointer -fsanitize=undefined -fsanitize=address)
fi

if [ $LINK_TYPE = static ]; then
	CLANG_FLAGS+=(-DSTATIC_BUILD)
fi

export LEL_CLANG_FLAGS=CLANG_FLAGS

#==================================================================Modules==================================================================

MODULE_DIR=$BUILD_DIR/Modules

if [ $LINK_TYPE = dynamic ]; then
	MODULE_EXT=.dylib
	MODULE_FLAGS=(-bundle)
else
	MODULE_EXT=.o
	MODULE_FLAGS=(-c)
fi

build_module(){
	MODULE_NAME="$1$MODULE_EXT"

	echo "Creating $MODULE_NAME"
	mkdir -p $MODULE_DIR

	if clang "${@:2}" $CLANG_FLAGS -F $BUILD_DIR -o $MODULE_DIR/$MODULE_NAME $MODULE_FLAGS; then
		if [ $BUILD_TYPE = release ] && [ $LINK_TYPE = dynamic ]; then
			strip -S $MODULE_DIR/$MODULE_NAME
		fi
	else
		>&2 echo "Failed to build $1"
	fi
}

if [ $LELGFX = YES ]; then
	if [ $LINK_TYPE = dynamic ]; then
		LELGFX_FLAGS+=(-framework Cocoa)
	fi

	build_module render_lelgfx "$CODE_DIR/render_lelgfx_macos.m" $LELGFX_FLAGS
fi

if [ $METAL = YES ]; then
	build_module render_metal "$CODE_DIR/render_metal.m"
fi

export LEL_MODULE_DIR=$MODULE_DIR

#==================================================================TestApp==================================================================

if [ $TESTAPP = YES ]; then
	build_module app "$CODE_DIR/app_test.c"
	TESTAPP_NAME=LelTest

	echo Creating $TESTAPP_NAME.app

	if [ $LEL_MODULES_ONLY = YES ]; then
		if [ $LINK_TYPE = dynamic ]; then
			$LEL_DIR/misc/create_bundle.sh -b APP $TESTAPP_NAME.app -p $MODULE_DIR # Only copy the modules into the bundle
		fi
	else
		TESTAPP_TEMP=$BUILD_DIR/TestAppTemp
		TESTAPP=$TESTAPP_TEMP/$TESTAPP_NAME
		TESTAPP_FLAGS=($CLANG_FLAGS -F $BUILD_DIR -framework Cocoa -framework Carbon)
		TESTAPP_BUNDLE=(-r $LEL_DIR/misc/launcher_res/Lel.icns)

		mkdir -p $TESTAPP_TEMP

		if [ $LINK_TYPE = dynamic ]; then
			TESTAPP_FLAGS+=(-rpath @executable_path/../../Frameworks -ldl)
			TESTAPP_BUNDLE+=(-p $MODULE_DIR)
		else
			TESTAPP_FLAGS+=($MODULE_DIR/app.o $MODULE_DIR/render_lelgfx.o)
		fi

		if clang $CODE_DIR/launcher_macos.m $TESTAPP_FLAGS -o $TESTAPP; then
			if [ BUILD_TYPE = release ]; then
				strip -S $TESTAPP
			fi
		else
			>&2 echo Failed to build $TESTAPP_NAME
		fi

		cp $LEL_DIR/misc/launcher_res/Info.plist $TESTAPP_TEMP
		$LEL_DIR/misc/patch_plist.sh -a $TESTAPP_NAME -d "Lel Test App" -e $TESTAPP_NAME -i Lel -v "0.1.0" $TESTAPP_TEMP/Info.plist

		if ! $LEL_DIR/misc/create_bundle.sh -b APP -i $TESTAPP_TEMP/Info.plist -e $TESTAPP -e $TESTAPP.dSYM $TESTAPP_BUNDLE $TESTAPP_NAME; then
			>&2 echo Unable to create app bundle
		fi

		rm -rf $TESTAPP_TEMP
	fi
fi
