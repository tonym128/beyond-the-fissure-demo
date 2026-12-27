#!/usr/bin/env python3
"""Lays the game's data out for the Saturn: pack.py ORIGINAL_DIR OUT_DIR. One file on the disc, with what a part needs in one piece."""
import importlib.util, math, struct, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("original", HERE.parent / "megadrive/pack.py") # reads the game's files
G = importlib.util.module_from_spec(spec); spec.loader.exec_module(G)
OUT = G.OUT
CODE, SHAPES, SECTOR = 0xA000, 0x10000, 2048 # as in main.c


def pitch(rate):
    """The sound chip's: octaves, and 1024ths of one more, from 44100."""
    o = math.floor(math.log2(rate / 44100)); f = round((rate / 44100 / 2 ** o - 1) * 1024)
    if f == 1024: o, f = o + 1, 0
    return (o & 15) << 11 | f


def main():
    (OUT / "cd").mkdir(parents=True, exist_ok=True)
    sys.path.insert(0, str(G.ROOT / "tools"))
    from port_to_original import their_rate
    res, disc, parts, table = G.resources(), bytearray(), [], []
    for part in G.PARTS:
        five = lambda c: c << 1 | c >> 3 # 4 bits a colour to the console's 5
        colours = struct.pack(">512H", *(0x8000 | five(c & 15) << 10 | five(c >> 4 & 15) << 5 | five(c >> 8 & 15) for c in struct.unpack(">512H", res[part[0]][:1024])))
        code = res[part[1]]; assert len(code) <= CODE
        assert not len(disc) % SECTOR
        start, first, memory, at = len(disc) // SECTOR, len(table), bytearray(), {}
        disc += colours + code.ljust(CODE, b"\0") + res[part[2]].ljust(SHAPES, b"\0") + res[G.actors(res, part)][:SHAPES].ljust(SHAPES, b"\0")
        disc += bytes(-len(disc) % SECTOR)
        for r, note in sorted(G.sounds(code)):
            if r not in res: continue
            d = res[r]; length, loop = (2 * x for x in struct.unpack(">HH", d[:4])); pcm = d[8:8 + length + loop]
            if r not in at:
                memory += bytes(-len(memory) % 4); at[r] = len(memory); memory += pcm + (b"\0\0\0\0" if not loop else b"")
            table.append(f"    {{{r}, {note}, {at[r]}, {length if loop else len(pcm)}, {len(pcm) if loop else len(pcm) + 2}, {pitch(their_rate(note))}, {int(loop > 0)}}},")
        assert len(memory) <= 0x7F000, len(memory)
        parts.append(f"    {{{start}, {len(disc) // SECTOR}, {len(memory)}, {first}, {len(table)}}},")
        disc += memory + bytes(-len(memory) % SECTOR)
        print(f"part {len(parts) - 1}: {len(code)} bytes of script, {len(memory)} of sound")
    disc += bytes(16384) # it is read in pieces of that
    (OUT / "cd/GAME.DAT").write_bytes(disc)
    for n in ("ABS", "BIB", "CPY"): (OUT / f"cd/{n}.TXT").write_text("Beyond the Fissure\n")
    (OUT / "data.h").write_text("// written by consoles/saturn/pack.py\n"
        + "static const struct { u16 sector, sounds; u32 sound_bytes; u16 first, last; } kParts[] = {\n" + "\n".join(parts) + "\n};\n"
        + "static const struct { u8 res, note; u32 at; u16 from, end, pitch, loops; } kSounds[] = {\n" + "\n".join(table) + "\n};\n"
        + "static const u8 kQuieter[] = {" + ",".join(str(min(255, round(-20 * math.log10(max(v, 0.1) / 63) / 0.375))) for v in range(64)) + "};\n"
        + "static const u16 kInverse[] = {0,65535," + ",".join(str(65536 // n) for n in range(2, 1300)) + "};\n")


main()
