#!/bin/sh
# Build "Beyond the Fissure.app" (Apple silicon and Intel) and zip it.
# Must run on a Mac with the Xcode command line tools and cmake.
# NOT YET TESTED: written on Linux, never run on a Mac.
set -eu
cd "$(dirname "$0")/../.."
[ "$(uname)" = Darwin ] || { echo "make mac has to run on a Mac (or use the 'Mac build' GitHub workflow)" >&2; exit 1; }
command -v cmake >/dev/null || { echo "cmake is missing: brew install cmake" >&2; exit 1; }
. packaging/sdl2.env

work=$(pwd)/.dev/mac
sdl="$work/sdl2"
export MACOSX_DEPLOYMENT_TARGET=11.0
mkdir -p "$work" dist
if [ ! -x "$sdl/bin/sdl2-config" ]; then
    tarball="$work/SDL2.tar.gz"
    curl -fsSL -o "$tarball" "https://github.com/libsdl-org/SDL/releases/download/release-$SDL2_VERSION/SDL2-$SDL2_VERSION.tar.gz"
    echo "$SDL2_SRC_SHA256  $tarball" | shasum -a 256 -c
    tar xf "$tarball" -C "$work"
    cmake -S "$work/SDL2-$SDL2_VERSION" -B "$work/sdl-build" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DSDL_SHARED=OFF -DSDL_STATIC=ON \
        -DSDL_TEST=OFF -DCMAKE_INSTALL_PREFIX="$sdl"
    cmake --build "$work/sdl-build" -j "$(sysctl -n hw.ncpu)"
    cmake --install "$work/sdl-build"
fi

python3 tools/embed_data.py data "$work/embedded_data.cpp"
app="$work/Beyond the Fissure.app"
rm -rf "$app"
mkdir -p "$app/Contents/MacOS"
cp packaging/mac/Info.plist "$app/Contents/Info.plist"
clang++ -std=c++11 -O2 -Wall -arch arm64 -arch x86_64 -Iinclude -Isrc -DBTF_EMBED_DATA \
    -I"$sdl/include" $RELEASE_SRCS "$work/embedded_data.cpp" \
    -o "$app/Contents/MacOS/beyond-the-fissure" $("$sdl/bin/sdl2-config" --static-libs)
# Ad-hoc signature: enough for Apple silicon to run it, not to satisfy Gatekeeper.
codesign --force --sign - "$app"
ditto -c -k --keepParent "$app" dist/beyond-the-fissure-mac.zip
ls -l dist/beyond-the-fissure-mac.zip
