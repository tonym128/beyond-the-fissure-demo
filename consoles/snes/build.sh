#!/bin/sh
# build.sh WORK_DIR: WORK_DIR has data.inc, data.bin and spc.bin. PLAIN=1 is for a cartridge without the SA-1.
set -e
HERE=$(cd "$(dirname "$0")" && pwd); cd "$1"
ca65 -g ${BTF_REPLAY:+-D BTF_REPLAY} ${PLAIN:+-D PLAIN} -I . -I "$HERE" --bin-include-dir . "$HERE/main.s" -o main.o -l main.lst
ld65 -C "$HERE/game.cfg" main.o -o program.bin -m game.map -Ln game.lbl
python3 - "$PLAIN" <<'P'
import sys
d = bytearray(open("program.bin", "rb").read()); assert len(d) == 0x8000, len(d)
if sys.argv[1]: d = bytearray(0x8000) + d # there the program is in the second half of the first 64 KB
at = len(d) - 0x24
d += open("data.bin", "rb").read(); assert len(d) <= 4 << 20; d += b"\xff" * ((4 << 20) - len(d))
d[at:at + 4] = b"\xff\xff\0\0"; s = sum(d) & 0xFFFF
d[at:at + 4] = (s ^ 0xFFFF).to_bytes(2, "little") + s.to_bytes(2, "little")
open("game.sfc", "wb").write(d); print(len(d), "bytes")
P
