#!/bin/zsh

# Parse command line

BUILD_TYPE=debug
LINK_TYPE=dynamic
TESTAPP=NO
LELGFX=YES
export LEL_MODULES_ONLY=NO # Exported so that other scripts can access the variable

while [[ $# -gt 0 ]]; do
	key="$1"

	case $key in
		--release)
			BUILD_TYPE=release
			shift
			;;
		--static)
			LINK_TYPE=static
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

BUILD_DIR=$(pwd)/build
cd $(dirname $0)
LEL_DIR=$(pwd)
LEL_CODE_DIR=$LEL_DIR/code

if ! [[ -d $BUILD_DIR ]]; then
	mkdir $BUILD_DIR
fi

if ! cd $BUILD_DIR; then
	>&2 echo Failed to create build directory
	exit 1
fi

# Setup compiler flags shared between all targets

CLANG_FLAGS=(-g -Wall -Wextra -pedantic -fvisibility=hidden -fobjc-arc -Wno-unused-function)

if [ $BUILD_TYPE = release ]; then
	CLANG_FLAGS+=(-O3 -DNDEBUG)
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
	MODULE_FLAGS=(-c -Wno-unused-command-line-argument)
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
	build_module render_lelgfx "$LEL_CODE_DIR/LelGfx/macOS.m" -framework Cocoa
fi

export LEL_MODULE_DIR=$MODULE_DIR

#==================================================================TestApp==================================================================

if [ $TESTAPP = YES ]; then
	build_module TestApp "$LEL_CODE_DIR/TestApp/testApp.c"

	if [ $LEL_MODULES_ONLY = YES ]; then
		if [ $LINK_TYPE = dynamic ]; then
			$LEL_DIR/misc/create_app_bundle.sh LelTest -r $MODULE_DIR # Only copy the modules into the bundle
		fi
	else
		TESTAPP_TEMP=$BUILD_DIR/TestAppTemp
		TESTAPP_NAME=LelTest
		TESTAPP=$TESTAPP_TEMP/$TESTAPP_NAME
		TESTAPP_FLAGS=($CLANG_FLAGS -F $BUILD_DIR -framework Cocoa -framework Carbon)
		TESTAPP_BUNDLE=(-r $LEL_CODE_DIR/Launcher/Res/Lel.icns)

		mkdir -p $TESTAPP_TEMP

		if [ $LINK_TYPE = dynamic ]; then
			TESTAPP_FLAGS+=(-rpath @executable_path/../Frameworks -ldl)
			TESTAPP_BUNDLE+=(-r $MODULE_DIR)
		else
			TESTAPP_FLAGS+=($MODULE_DIR/TestApp.o $MODULE_DIR/render_lelgfx.o)
		fi

		if clang $LEL_CODE_DIR/Launcher/macOS.m $TESTAPP_FLAGS -rpath @executable_path/../../Frameworks -o $TESTAPP; then
			if [ BUILD_TYPE = release ]; then
				strip -S $TESTAPP
			fi
		else
			>&2 echo Failed to build $TESTAPP_NAME
		fi

		cp $LEL_CODE_DIR/Launcher/Res/Info.plist $TESTAPP_TEMP
		$LEL_DIR/misc/patch_plist.sh -a LelTest $TESTAPP_TEMP/Info.plist -v "0.1.0"
		$LEL_DIR/misc/create_app_bundle.sh LelTest -p $TESTAPP_TEMP/Info.plist -b $TESTAPP -b $TESTAPP.dSYM $TESTAPP_BUNDLE

		rm -rf $TESTAPP_TEMP
	fi
fi
