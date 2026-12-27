#!/bin/sh
# Inside the container: build.sh BUILD_DIR FLAGS... compiles the engine, engine.bin and its names, engine.noi
set -e
here=$(cd "$(dirname "$0")"; pwd); cd "$1"; shift
sdasz80 -plosgff start.rel start.s
sdcc -mz80 --opt-code-speed --max-allocs-per-node 20000 --std-sdcc11 "$@" -I. -c "$here/main.c" -o main.rel
sdcc -mz80 --no-std-crt0 --code-loc 0x70 --data-loc 0xC400 -Wl-j -Wl-m start.rel main.rel -o engine.ihx
makebin -s 16384 engine.ihx engine.bin
