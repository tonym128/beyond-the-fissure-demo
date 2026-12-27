#!/usr/bin/env python3
"""build.py WORK_DIR OUT.nes: the NES game built from the ground up. MMC5, 256 KB of program, 512 KB of tiles."""
import subprocess, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent; work, out = Path(sys.argv[1]), Path(sys.argv[2]); inc = work / "data.inc"
if not inc.exists() or inc.stat().st_mtime < max((HERE / f).stat().st_mtime for f in ("art.py", "audio.py", "pack.py")): subprocess.run([sys.executable, str(HERE / "pack.py"), str(work)], check=True)
subprocess.run(["ca65", "-g", "-I", str(work), "-l", str(work / "game.lst"), "-o", str(work / "game.o"), str(HERE / "game.s")], check=True)
subprocess.run(["ld65", "-C", str(HERE / "nes3.cfg"), "-Ln", str(work / "game.lbl"), "-m", str(work / "game.map"), "-o", str(work / "code.bin"), str(work / "game.o")], check=True)
rom = (work / "banks.bin").read_bytes() + (work / "code.bin").read_bytes(); assert len(rom) == 1 << 18, len(rom)
out.write_bytes(b"NES\x1A" + bytes([16, 64, 0x50, 0x08, 0, 0, 0, 0, 0, 0, 0, 0]) + rom + (work / "chr.bin").read_bytes()); print(out, out.stat().st_size, "bytes")
