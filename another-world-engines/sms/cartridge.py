#!/usr/bin/env python3
"""Puts the cartridge together: cartridge.py BUILD_DIR FILE. The engine's 16 KB, then the banks; and the header that the consoles look for."""
import sys
from pathlib import Path

build, out = Path(sys.argv[1]), Path(sys.argv[2])
engine = (build / "engine.bin").read_bytes().rstrip(b"\xFF"); assert len(engine) <= 0x3FF0, "the engine is too large"
rom = bytearray(engine.ljust(0x4000, b"\0") + (build / "banks.bin").read_bytes()); size = 0x20000
while size < len(rom): size *= 2
assert size <= 4 << 20
rom += b"\xFF" * (size - len(rom)); whole = sum(rom[:0x3FF0]) + sum(rom[0x4000:0x8000]) & 0xFFFF
rom[0x3FF0:0x4000] = b"TMR SEGA  " + whole.to_bytes(2, "little") + bytes([0, 0, 0, 0x7C if out.suffix == ".gg" else 0x4C]) # for all regions; the sum of the first 32 KB
out.write_bytes(rom)
print(f"{size >> 10} KB, engine {len(engine)}, {rom.count(0xFF)} bytes of FF")
