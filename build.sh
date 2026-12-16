#!/bin/sh

# Builds the launcher and the modules. Intermediate files go to $BUILD_DIR, the runnable launcher with its modules
# and init.cfg is installed into bin (see build.c).
# Usage: ./build.sh [clean] [--debug | --release | --profiling] [-v] [-j<jobs>] [<target>...]

set -e

BUILD_DIR="${BUILD_DIR:-.build}"
cd "$(dirname "$0")"

if [ "$1" = "clean" ]; then
	if [ -d "$BUILD_DIR" ]; then
		echo "Removing $BUILD_DIR directory..."
		rm -rf "$BUILD_DIR"
	fi

	exit 0
fi

if [ ! -f build/build.h ]; then
	echo "build/build.h not found. Make sure the submodule is checked out: git submodule update --init"
	exit 1
fi

if ! command -v clang > /dev/null; then
	echo "clang not found. Install the Xcode command line tools: xcode-select --install"
	exit 1
fi

if [ ! -x "$BUILD_DIR/build" ]; then
	mkdir -p "$BUILD_DIR"
	clang build.c -o "$BUILD_DIR/build"
fi

exec "$BUILD_DIR/build" -b "$BUILD_DIR" "$@"
