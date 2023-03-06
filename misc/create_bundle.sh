#!/bin/zsh

BUNDLE_TYPE=APP
BUNDLE_NAME=""
IOS_BUNDLE=NO
PLIST=""
BIN=()
RES=()
FMWKS=()
PLUGINS=()

while [[ $# -gt 0 ]]; do
	key="$1"

	case $key in
		-b|--bundle)
			BUNDLE_TYPE="$2"
			shift
			shift
			;;
		-n|--name)
			BUNDLE_NAME="$2"
			shift
			shift
			;;
		--ios)
			IOS_BUNDLE=YES
			shift
			;;
		-i|--info-plist)
			PLIST="$2"
			shift
			shift
			;;
		-e|--executable)
			BIN+="$2"
			shift
			shift
			;;
		-r|--resource)
			RES+="$2"
			shift
			shift
			;;
		-f|--framework)
			FMWKS+="$2"
			shift
			shift
			;;
		-p|--plugin)
			PLUGINS+="$2"
			shift
			shift
			;;
		*)
			BUNDLE_NAME="$1"
			shift
			;;
	esac
done

if [[ $BUNDLE_NAME = "" ]]; then
	>&2 echo Bundle name not specified
	exit 1
fi

if [ $BUNDLE_TYPE = APP ]; then
	BUNDLE_NAME=$BUNDLE_NAME.app
	rm -rf $BUNDLE_NAME # Delete existing bundle to avoid issues with code signature

	if [ $IOS_BUNDLE = NO ]; then
		BUNDLE_CONTENTS=$BUNDLE_NAME/Contents
		BUNDLE_BIN=$BUNDLE_CONTENTS/MacOS
		BUNDLE_RES=$BUNDLE_CONTENTS/Resources
		APP_FMWKS=$BUNDLE_CONTENTS/Frameworks
		APP_PLUGINS=$BUNDLE_CONTENTS/PlugIns
	else
		BUNDLE_CONTENTS=$BUNDLE_NAME
		BUNDLE_BIN=$BUNDLE_CONTENTS
		BUNDLE_RES=$BUNDLE_CONTENTS
		APP_FMWKS=$BUNDLE_CONTENTS/Frameworks
		APP_PLUGINS=$BUNDLE_CONTENTS/PlugIns
	fi

	# Copy frameworks and plugins for app bundles only

	for i in $FMWKS; do
		mkdir -p $APP_FMWKS
		cp -R $i $APP_FMWKS 2>/dev/null
	done

	for i in $PLUGINS; do
		mkdir -p $APP_PLUGINS
		cp -R $i $APP_PLUGINS 2>/dev/null
	done
elif [ $BUNDLE_TYPE = FMWK ]; then
	BUNDLE_NAME=$BUNDLE_NAME.framework
	BUNDLE_CONTENTS=$BUNDLE_NAME/Versions/A
	BUNDLE_BIN=$BUNDLE_CONTENTS
	BUNDLE_RES=$BUNDLE_CONTENTS/Resources
	rm -rf $BUNDLE_NAME # Delete existing bundle to avoid issues with code signature
else
	>&2 echo Invalid bundle type
	exit 1
fi

if [[ $PLIST != "" ]]; then
	if [ $BUNDLE_TYPE = FMWK ]; then
		PLIST_DIR=$BUNDLE_RES
	else
		PLIST_DIR=$BUNDLE_CONTENTS
	fi

	mkdir -p $PLIST_DIR
	cp $PLIST $PLIST_DIR
fi

mkdir -p $BUNDLE_BIN

if [ $BUNDLE_TYPE = FMWK ]; then
	ln -sfh ./A $BUNDLE_NAME/Versions/Current
fi

for i in $BIN; do
	cp -R $i $BUNDLE_BIN

	if [ $BUNDLE_TYPE = APP ] && file $i | grep -q executable; then
		if [ $IOS_BUNDLE = NO ]; then
			RPATH=@executable_path/../../Frameworks
		else
			RPATH=@executable_path/Frameworks
		fi

		# Only add rpath if it doesn't already exist
		if ! otool -l $i | grep -q $RPATH; then
			install_name_tool -add_rpath $RPATH $i
		fi
	elif [ $BUNDLE_TYPE = FMWK ]; then
		BASENAME=$(basename $i)
		ln -sfh Versions/A/$BASENAME $BUNDLE_NAME/$BASENAME
	fi
done

for i in $RES; do
	mkdir -p $BUNDLE_RES
	cp -R $i $BUNDLE_RES
done

exit 0
