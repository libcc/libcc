#!/usr/bin/env bash

TARGET_SUF=.so
PLATFORM=linux

KERNEL_NAME="$(uname -s)"
KERNEL_VERSION="$(uname -r)"
ARCHITECTURE="$(uname -m 2>/dev/null || echo unknown)"

#MINGW64
if [[ $KERNEL_NAME == MINGW64* ]];then
	KERNEL_NAME="Windows"
fi

case $KERNEL_NAME in
"FreeBSD")
	PLATFORM="freebsd"
	;;
"Linux")
	PLATFORM="linux"
	;;
"Darwin")
	PLATFORM="osx"
	TARGET_SUF=.dylib
	;;
"SunOS")
	PLATFORM="solaris"
	;;
"Windows")
	PLATFORM="Windows"
	TARGET_SUF=.dll
	;;
*)
	echo "Unknown platform" >&2
	exit 1
esac

mkdir -p ${ARCHITECTURE}/Debug
mkdir -p ${ARCHITECTURE}/Release

cp -f ../bin/${ARCHITECTURE}/debug/libcc$TARGET_SUF ${ARCHITECTURE}/Debug/
cp -f ../bin/${ARCHITECTURE}/release/libcc$TARGET_SUF ${ARCHITECTURE}/Release/