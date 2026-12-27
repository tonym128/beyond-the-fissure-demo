# Builds the Linux and Windows downloads. Ubuntu 22.04 on purpose: a Linux
# program only runs on systems whose glibc is at least as new as the builder's.
FROM ubuntu:22.04

RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates curl g++ make mingw-w64 pkg-config python3 \
        libasound2-dev libpulse-dev libudev-dev libdbus-1-dev \
        libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev \
        libxss-dev libxfixes-dev libwayland-dev libxkbcommon-dev libdecor-0-dev \
        wayland-protocols libgl-dev libegl-dev libgles-dev \
    && rm -rf /var/lib/apt/lists/*

COPY sdl2.env /tmp/sdl2.env
RUN . /tmp/sdl2.env && cd /tmp \
    && base=https://github.com/libsdl-org/SDL/releases/download/release-$SDL2_VERSION \
    && curl -fsSLO $base/SDL2-$SDL2_VERSION.tar.gz \
    && curl -fsSLO $base/SDL2-devel-$SDL2_VERSION-mingw.tar.gz \
    && echo "$SDL2_SRC_SHA256  SDL2-$SDL2_VERSION.tar.gz" | sha256sum -c \
    && echo "$SDL2_MINGW_SHA256  SDL2-devel-$SDL2_VERSION-mingw.tar.gz" | sha256sum -c \
    && tar xf SDL2-$SDL2_VERSION.tar.gz && tar xf SDL2-devel-$SDL2_VERSION-mingw.tar.gz \
    && mv SDL2-$SDL2_VERSION/x86_64-w64-mingw32 /opt/sdl2-windows \
    && (tar xf SDL2-$SDL2_VERSION.tar.gz && cd SDL2-$SDL2_VERSION \
        && ./configure --prefix=/opt/sdl2-linux --disable-shared --enable-static >/dev/null \
        && make -j"$(nproc)" >/dev/null && make install >/dev/null) \
    && rm -rf /tmp/SDL2*
