#!/usr/bin/env python3
"""Puts the cartridge together: cartridge.py BUILD_DIR FILE. The engine's 16 KB, then the banks; and the header that the console looks at."""
import sys
from pathlib import Path

build, out = Path(sys.argv[1]), Path(sys.argv[2])
engine = (build / "engine.bin").read_bytes()[:0x4000].rstrip(b"\xFF\0") + bytes(2); assert len(engine) <= 0x4000, "the engine is too large"
rom = bytearray(engine.ljust(0x4000, b"\0") + (build / "banks.bin").read_bytes()); size = 0x8000
while size < len(rom): size *= 2
assert size <= 4 << 20
rom += b"\xFF" * (size - len(rom))
rom[0x104:0x134] = bytes.fromhex("CEED6666CC0D000B03730083000C000D0008111F8889000EDCCC6EE6DDDDD999BBBB67636E0EECCCDDDC999FBBB9333E") # it does not start a cartridge without
rom[0x134:0x14D] = b"BEYONDFISSURE".ljust(15, b"\0") + bytes([0xC0]) + b"00" + bytes([0, 0x1A, (size >> 16).bit_length(), 3, 1, 0x33, 0]) # only for the Color; MBC5 with 32 KB of memory
check = 0
for b in rom[0x134:0x14D]: check = check - b - 1 & 255
rom[0x14D] = check; rom[0x14E:0x150] = b"\0\0"; rom[0x14E:0x150] = (sum(rom) & 0xFFFF).to_bytes(2, "big")
out.write_bytes(rom)
print(f"{size >> 10} KB, engine {len(engine)}")
