#!/bin/zsh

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

echo Creating $BUNDLE_NAME

rm -rf $BUNDLE_NAME # Delete existing bundle to avoid issues with code signature. Fuck you Apple!!!

if [ $IOS_BUNDLE = NO ]; then
	APP_CONTENTS=$BUNDLE_NAME/Contents
	APP_BIN=$APP_CONTENTS/MacOS
	APP_FMWKS=$APP_CONTENTS/Frameworks
	APP_PLUGINS=$APP_CONTENTS/PlugIns
	APP_RES=$APP_CONTENTS/Resources
else
	APP_CONTENTS=$BUNDLE_NAME
	APP_BIN=$APP_CONTENTS
	APP_FMWKS=$APP_CONTENTS/Frameworks
	APP_PLUGINS=$APP_CONTENTS/PlugIns
	APP_RES=$APP_CONTENTS
fi

if [[ $PLIST != "" ]]; then
	mkdir -p $APP_CONTENTS
	cp $PLIST $APP_CONTENTS
fi

mkdir -p $APP_BIN

for i in $BIN; do
	cp -R $i $APP_BIN
done

for i in $RES; do
	mkdir -p $APP_RES
	cp -R $i $APP_RES
done

for i in $FMWKS; do
	mkdir -p $APP_FMWKS
	cp -R $i $APP_FMWKS 2>/dev/null
done

for i in $PLUGINS; do
	mkdir -p $APP_PLUGINS
	cp -R $i $APP_PLUGINS 2>/dev/null
done

exit 0
