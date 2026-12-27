#!/bin/sh
# build.sh WORK_DIR: WORK_DIR has data.s, data.h and replay_keys.h.
set -e
HERE=$(cd "$(dirname "$0")" && pwd); cd "$1"
BIN=/opt/devkitpro/devkitARM/bin/arm-none-eabi-
CPU="-mcpu=arm7tdmi -marm"
"${BIN}gcc" $CPU -c data.s -o data.o
"${BIN}gcc" $CPU -c "$HERE/irq.s" -o irq.o
"${BIN}gcc" $CPU -I. -std=gnu11 -O3 -Wall -ffunction-sections -fno-strict-aliasing -fno-tree-loop-distribute-patterns ${BTF_REPLAY:+-DBTF_REPLAY} -c "$HERE/main.c" -o main.o
"${BIN}gcc" $CPU -specs=gba.specs main.o irq.o data.o -o game.elf -Wl,-Map,game.map
"${BIN}size" -A game.elf | grep -vE "debug|comment|attributes"
"${BIN}nm" game.elf | grep " stats$"
"${BIN}objcopy" -O binary game.elf game.gba
/opt/devkitpro/tools/bin/gbafix game.gba -p -tBTFISSURE -cBTFE -m00
