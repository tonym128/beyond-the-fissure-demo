#!/bin/sh
# build_floppy.sh WORK_DIR: WORK_DIR has disks.h, disks.json, the packed parts and replay_keys.h. Makes the program for a 68000, and the floppies.
set -e
HERE=$(cd "$(dirname "$0")" && pwd); cd "$1"
m68k-amigaos-gcc -noixemul -nostartfiles -m68000 -O2 -fomit-frame-pointer -Wall -Wno-pointer-sign -I. -DFLOPPY ${BTF_REPLAY:+-DBTF_REPLAY} ${BTF_PROFILE:+-DBTF_PROFILE=$BTF_PROFILE} ${BTF_VERIFY:+-DBTF_VERIFY=$BTF_VERIFY} ${BTF_PART:+-DBTF_PART=$BTF_PART -DBTF_TICK=$BTF_TICK} "$HERE/start.s" "$HERE/main.c" -Wl,-Map=Fissure.map -s -o Fissure
if grep -E "^ *\.text.*lib(nix|gcc|c)[^ ]*\.a" Fissure.map | grep -vE " 0x0+ "; then echo "these may call the system, which is not there"; exit 1; fi
m68k-amigaos-as --register-prefix-optional -m68000 "$HERE/boot.s" -o boot.o
m68k-amigaos-objcopy -O binary -j .text boot.o boot.bin
python3 "$HERE/floppy.py" disks .
