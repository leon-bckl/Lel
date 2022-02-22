#!/bin/zsh

# Parse command-line

PLIST_FILE=""
APP_NAME=""
APP_ICON="Lel"
VERSION=""
VERSION_SUFFIX=""
BUILD_NUMBER=""

while [[ $# -gt 0 ]]; do
	key="$1"

	case $key in
		-a|--app-name)
			APP_NAME="$2"
			shift
			shift
			;;
		-i|--app-icon)
			APP_ICON="$2"
			shift
			shift
			;;
		-v|--version)
			VERSION="$2"
			shift
			shift
			;;
		-s|--version-suffix)
			VERSION_SUFFIX="$2"
			shift
			shift
			;;
		-b|--build-number)
			BUILD_NUMBER="$2"
			shift
			shift
			;;
		*)
			PLIST_FILE="$1"
			shift
			;;
	esac
done

if [ $PLIST_FILE = "" ]; then
	>&2 echo "ERROR: Input plist not specified"
	exit 1
fi

sed -i "" -e s/'${BUILD_MACHINE_OS_BUILD}'/$(sw_vers -buildVersion)/g -e s/'${VERSION}'/$VERSION/g -e s/'${VERSION_SUFFIX}'/$VERSION_SUFFIX/g -e s/'${BUILD}'/$BUILD_NUMBER/g -e s/'${APP_NAME}'/$APP_NAME/g -e s/'${APP_ICON}'/$APP_ICON/g $PLIST_FILE
