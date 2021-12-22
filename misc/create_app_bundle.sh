#!/bin/zsh

APP_NAME=""
IOS_BUNDLE=NO
PLIST=""
BIN=()
RES=()
FMWKS=()

while [[ $# -gt 0 ]]; do
	key="$1"

	case $key in
		--ios)
			IOS_BUNDLE=YES
			shift
			;;
		-p|--plist)
			PLIST="$2"
			shift
			shift
			;;
		-b|--bin)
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
		*)
			APP_NAME="$1"
			shift
			;;
	esac
done

if [ $APP_NAME = "" ]; then
	>&2 echo App name not specified
	exit 1
fi

APP=$APP_NAME.app

echo Creating $APP

if [ $IOS_BUNDLE = NO ]; then
	APP_CONTENTS=$APP/Contents
	APP_BIN=$APP_CONTENTS/MacOS
	APP_FMWKS=$APP_CONTENTS/Frameworks
	APP_RES=$APP_CONTENTS/Resources
else
	APP_CONTENTS=$APP
	APP_BIN=$APP_CONTENTS
	APP_FMWKS=$APP_CONTENTS/Frameworks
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

exit 0
