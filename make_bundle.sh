#!/bin/sh

set -e

cd "$(dirname "$0")"

INSTALL_DIR="bin"
APP_NAME="Lel"
VERSION="0.1.0"
PLIST="$INSTALL_DIR/Info.plist"

./build.sh "$@"

echo "Making $INSTALL_DIR/$APP_NAME.app..."
cp misc/launcher_res/Info.plist "$PLIST"
misc/patch_plist.sh -a "$APP_NAME" -d "Lel Launcher" -e "$APP_NAME" -i Lel -v "$VERSION" "$PLIST"
misc/create_bundle.sh -b APP -i "$PLIST" -e "$INSTALL_DIR/$APP_NAME" -r misc/launcher_res/Lel.icns -r "$INSTALL_DIR/init.cfg" \
	-p "$INSTALL_DIR/Modules/" "$INSTALL_DIR/$APP_NAME"
rm "$PLIST"
