#!/bin/bash

# Setup build directory

BUILD_DIR="$(pwd)/build"
MODULE_DIR="$BUILD_DIR/Modules"

SOURCE_LOC="${BASH_SOURCE[0]}"
while [ -h "$SOURCE_LOC" ]; do
  LEL_CODE_DIR="$(cd -P "$( dirname "$SOURCE_LOC")" >/dev/null 2>&1 && pwd)"
  SOURCE_LOC="$(readlink "$SOURCE_LOC")"
  [[ $SOURCE_LOC != /* ]] && SOURCE_LOC="$LEL_CODE_DIR/$SOURCE_LOC"
done
LEL_CODE_DIR="$(cd -P "$(dirname "$SOURCE_LOC")" >/dev/null 2>&1 && pwd)/code"

if ! [ -d $BUILD_DIR ]; then
	mkdir $BUILD_DIR
fi

if ! cd $BUILD_DIR; then
	echo Failed to create build directory
	exit
fi

# Get custom settings from the environment

if [ -z "$APP_NAME" ]; then
	APP_NAME=Launcher
fi

# Setup compiler flags shared between all targets

GCC_FLAGS="-g -Wall -Wextra -pedantic -fvisibility=hidden -fPIC"

if [ "$1:l" = "release" ]; then
	GCC_FLAGS="$GCC_FLAGS -O3 -DNDEBUG"
else
	GCC_FLAGS="$GCC_FLAGS -O0 -DDEBUG=1"
fi

echo Building Lel

if ! gcc "$LEL_CODE_DIR/Lel/lel.c" $GCC_FLAGS --shared -DAPI=EXPORT -o Lel.so -lm -Wl,-soname,Lel.so; then
	>&2 echo Failed to build Lel
	exit 1
fi

echo Building $APP_NAME

if ! gcc "$LEL_CODE_DIR/Launcher/linux.c" $GCC_FLAGS -DAPP_NAME="\"$APP_NAME\"" -I$LEL_CODE_DIR $BUILD_DIR/Lel.so -o $APP_NAME -pthread -ldl -Wl,-rpath='${ORIGIN}'; then
	>&2 echo Failed to build Launcher
	exit 1
fi
