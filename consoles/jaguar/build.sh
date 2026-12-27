#!/bin/sh
# build.sh WORK_DIR: WORK_DIR has data.s, data.h, replay_keys.h, sound.bin and lines.bin: the sound and graphics processors' programs
set -e
HERE=$(cd "$(dirname "$0")" && pwd); cd "$1"
P=${PREFIX:-/opt/toolchains/sega/m68k-elf/bin/m68k-elf-}
printf '    .section .rodata\n    .align 4\n    .global sound_code, sound_end\nsound_code: .incbin "sound.bin"\n    .align 4\nsound_end:\n    .global lines_code, lines_end\nlines_code: .incbin "lines.bin"\n    .align 4\nlines_end:\n' > sound_code.s
F="-m68000 -Wall -ffreestanding -fno-builtin-memcpy -fomit-frame-pointer -I."
"${P}gcc" $F -std=gnu11 -O3 ${BTF_REPLAY:+-DBTF_REPLAY} -c "$HERE/main.c" -o main.o
for s in "$HERE/start.s" data.s sound_code.s; do "${P}gcc" -m68000 -c "$s" -o "$(basename "$s" .s).o"; done
"${P}gcc" -m68000 -nostdlib -T "$HERE/cart.ld" start.o main.o sound_code.o data.o -lgcc -o game.elf
"${P}objcopy" -O binary game.elf game.bin
"${P}size" game.elf
python3 - <<'P'
d = open("game.bin", "rb").read(); size = 2 << 20
while size < len(d): size += 2 << 20
assert size <= 6 << 20; open("game.j64", "wb").write(d + b"\xff" * (size - len(d))); print(len(d), "of", size, "bytes")
P
