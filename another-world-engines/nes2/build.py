#!/usr/bin/env python3
"""build.py ORIGINAL_DIR WORK_DIR KEYS_FILE TRACE.gz OUT.nes [replay]: the cartridge for the NES, second engine."""
import struct, subprocess, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent


def build(original, work, keys, trace, out, replay=False):
    work = Path(work); work.mkdir(parents=True, exist_ok=True); sym = work / "engine.lbl"; code = work / "engine.bin"
    def engine():
        subprocess.run(["ca65", "-g", *(["-D", "REPLAY"] if replay else []), "-I", str(work), "-I", str(HERE), "-l", str(work / "engine.lst"), "-o", str(work / "engine.o"), str(HERE / "engine.s")], check=True)
        subprocess.run(["ld65", "-C", str(HERE / "engine.cfg"), "-Ln", str(sym), "-m", str(work / "engine.map"), "-o", str(code), str(work / "engine.o")], check=True)
    pack = lambda s: subprocess.run([sys.executable, str(HERE / "pack.py"), str(original), str(work), str(keys), str(s), str(trace), *(["replay"] if replay else [])], check=True)
    inc = work / "data.inc"
    if not inc.exists() or inc.stat().st_mtime < max(f.stat().st_mtime for f in HERE.glob("*.py")) or replay != ("REPLAY_BANK = 0\n" not in (work / "data.inc").read_text()): pack("-")
    engine(); pack(sym); before = sym.read_bytes(); engine()
    if sym.read_bytes() != before: pack(sym); engine()        # the tables' size had changed
    rom = (work / "banks.bin").read_bytes() + code.read_bytes(); assert len(rom) == 1 << 20, len(rom)
    # NES 2.0: MMC5, 1 MB, 8 KB of memory for tiles, 64 KB for the rest
    Path(out).write_bytes(b"NES\x1A" + bytes([64, 0, 0x50, 0x08, 0, 0, 0x0A, 0x07, 0, 0, 0, 0]) + rom)


if __name__ == "__main__": build(*sys.argv[1:6], replay="replay" in sys.argv)
