#!/bin/sh
# build.sh SGDK_DIR WORK_DIR: WORK_DIR has data.s, data.h and replay_keys.h. PREFIX says which compiler.
set -e
HERE=$(cd "$(dirname "$0")" && pwd); GDK=$1; cd "$2"
CC=${PREFIX:-/opt/toolchains/sega/m68k-elf/bin/m68k-elf-}
mkdir -p out
INC="-I. -I$GDK/inc -I$GDK/res"
FLAGS="-DSGDK_GCC -m68000 -Wall -fno-builtin -ffunction-sections -fdata-sections -fms-extensions -fomit-frame-pointer -fno-lto"
"${CC}gcc" $INC $FLAGS -c "$HERE/header.c" -o out/header.o
"${CC}objcopy" -O binary out/header.o out/rom_header.bin
cp "$GDK/src/boot/sega.s" out/sega.s
"${CC}gcc" -x assembler-with-cpp -Wa,--register-prefix-optional,--bitwise-or $INC $FLAGS -c out/sega.s -o out/sega.o
"${CC}gcc" -x assembler-with-cpp -Wa,--register-prefix-optional $FLAGS -c "$HERE/spans.s" -o out/spans.o
"${CC}gcc" -x assembler-with-cpp -Wa,--register-prefix-optional $INC $FLAGS -c "$HERE/ready.s" -o out/ready.o
"${CC}nm" out/ready.o | python3 -c "import sys; s = {l.split()[2]: int(l.split()[0], 16) for l in sys.stdin}; w = [k for k in s if k.split('_')[1].isdigit()]; assert len(w) == 8 and all(s[k] - s['ready_code'] == int(k.split('_')[1]) for k in w), s"
"${CC}gcc" $INC $FLAGS -c data.s -o out/data.o
"${CC}gcc" $INC $FLAGS -std=gnu11 -O3 -fno-web -fno-gcse -fno-tree-loop-ivcanon ${BTF_REPLAY:+-DBTF_REPLAY} ${BTF_PROFILE:+-DBTF_PROFILE} -c "$HERE/main.c" -o out/main.o
"${CC}gcc" -m68000 -n -T "$GDK/md.ld" -nostdlib out/sega.o out/main.o out/spans.o out/ready.o out/data.o "$GDK/lib/libmd.a" "$("${CC}gcc" -m68000 -print-libgcc-file-name)" -o out/rom.out -Wl,--gc-sections -fno-lto
"${CC}objcopy" -O binary out/rom.out out/rom.bin
"${CC}size" -A out/rom.out | grep -E "text|data|bss"
python3 - <<'P'
d = bytearray(open("out/rom.bin", "rb").read())
size = 1 << (len(d) - 1).bit_length()
assert size <= 4 << 20, f"{len(d) - (4 << 20)} bytes more than the console can reach"
d += b"\xff" * (size - len(d))
d[0x1A4:0x1A8] = (size - 1).to_bytes(4, "big")
d[0x18E:0x190] = (sum(d[0x200::2]) * 256 + sum(d[0x201::2]) & 0xFFFF).to_bytes(2, "big")
open("game.md", "wb").write(d); print(f"{size} bytes")
P
