#!/bin/sh
# Inside the container: build.sh BUILD_DIR FLAGS... compiles the engine, engine.bin and its names, engine.noi
set -e
here=$(cd "$(dirname "$0")"; pwd); cd "$1"; shift
sdasgb -plosgff start.rel start.s
sdcc -msm83 --opt-code-speed --max-allocs-per-node 20000 --std-sdcc11 "$@" -I. -c "$here/main.c" -o main.rel
sdcc -msm83 --no-std-crt0 --code-loc 0x150 --data-loc 0xC780 -Wl-j -Wl-m start.rel main.rel -o engine.ihx
makebin -s 32768 engine.ihx engine.bin
