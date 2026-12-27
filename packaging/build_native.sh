#!/bin/sh
# Runs inside the container made from packaging/Dockerfile.
# usage: build_native.sh linux|windows
set -eu
cd /src
work=$(mktemp -d)
python3 tools/embed_data.py data "$work/embedded_data.cpp"
flags="-std=c++11 -O2 -Wall -Iinclude -Isrc -DBTF_EMBED_DATA"
sources="$RELEASE_SRCS $work/embedded_data.cpp"

case "$1" in
linux)
    out=dist/beyond-the-fissure-linux
    g++ $flags -I/opt/sdl2-linux/include $sources -o "$out" -s \
        -static-libstdc++ -static-libgcc $(/opt/sdl2-linux/bin/sdl2-config --static-libs)
    ;;
windows)
    out=dist/beyond-the-fissure-windows.exe
    x86_64-w64-mingw32-g++-posix $flags -I/opt/sdl2-windows/include \
        $sources -o "$out" -s -static -L/opt/sdl2-windows/lib \
        -lmingw32 -lSDL2main -lSDL2 -mwindows -lm -ldinput8 -ldxguid -ldxerr8 -luser32 \
        -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lshell32 -lsetupapi -lversion -luuid
    ;;
*) echo "unknown target $1" >&2; exit 2 ;;
esac
rm -rf "$work"
ls -l "$out"
