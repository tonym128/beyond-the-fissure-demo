#!/usr/bin/env python3
"""make.py ORIGINAL_DIR WORK_DIR KEYS_FILE OUT.nes [replay] [part=N to begin with]: the whole game for the NES, third version. MMC5, 1 MB of program, 1 MB of tiles."""
import subprocess, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent


def make(original, work, keys, out, replay=False, part=1):
    work = Path(work); work.mkdir(parents=True, exist_ok=True); sym = work / "engine.lbl"
    def engine():
        subprocess.run(["ca65", "-g", *(["-D", "REPLAY"] if replay else []), "-D", f"FIRST_PART={part}", "-I", str(work), "-I", str(HERE), "-l", str(work / "engine.lst"), "-o", str(work / "engine.o"), str(HERE / "engine.s")], check=True)
        subprocess.run(["ld65", "-C", str(HERE / "engine.cfg"), "-Ln", str(sym), "-m", str(work / "engine.map"), "-o", str(work / "engine.bin"), str(work / "engine.o")], check=True)
    def lay(s): subprocess.run([sys.executable, str(HERE / "lay.py"), str(original), str(work), str(keys), str(s), *(["replay"] if replay else [])], check=True)
    if not (work / "data.inc").exists(): lay("-")
    try: engine()
    except subprocess.CalledProcessError: lay("-"); engine()
    lay(sym); before = sym.read_bytes(); engine()
    if sym.read_bytes() != before: lay(sym); engine()           # a table's size had changed
    rom = (work / "banks.bin").read_bytes() + (work / "engine.bin").read_bytes(); assert len(rom) == 1 << 20, len(rom)
    # NES 2.0: MMC5, 1 MB and 1 MB, 32 KB of memory that a battery keeps: the stage that was reached is in it
    Path(out).write_bytes(b"NES\x1A" + bytes([64, 128, 0x52, 0x08, 0, 0, 0x90, 0, 0, 0, 0, 0]) + rom + (work / "chr.bin").read_bytes()); print(out, Path(out).stat().st_size, "bytes")


if __name__ == "__main__": make(*sys.argv[1:5], replay="replay" in sys.argv, part=next((int(a[5:]) for a in sys.argv if a.startswith("part=")), 1))
