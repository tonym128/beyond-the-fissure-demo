#!/usr/bin/env python3
"""Lays the game's data out for the 3DO: pack.py ORIGINAL_DIR OUT_DIR. A file on the disc for each part, with all it needs in one piece."""
import importlib.util, struct, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("original", HERE.parent / "megadrive/pack.py") # reads the game's files
G = importlib.util.module_from_spec(spec); spec.loader.exec_module(G)
OUT = G.OUT
BLOCK = 2048


def fours(d): return d + bytes(-len(d) % 4)


def main():
    (OUT / "disc/Parts").mkdir(parents=True, exist_ok=True)
    sys.path.insert(0, str(G.ROOT / "tools"))
    from port_to_original import their_rate
    res, parts, table, most = G.resources(), [], [], 0
    for n, part in enumerate(G.PARTS):
        code = res[part[1]]; d = bytearray(res[part[0]][:1024]); where, first, at = [], len(table), {}
        for what in code, res[part[2]], res[G.actors(res, part)]: where.append(len(d)); d += fours(what)
        for r, note in sorted(G.sounds(code)):
            if r not in res: continue
            s = res[r]; length, loop = (2 * x for x in struct.unpack(">HH", s[:4])); pcm = s[8:8 + length + loop]
            begin = end = -1
            if loop: # the sound chip counts in fours: the loop starts on one, and is as often in there as it takes to end on one
                turn = pcm[length:]; begin = length + 3 & ~3
                pcm = pcm[:length] + turn[:begin - length]; turn = turn[(begin - length) % loop:] + turn[:(begin - length) % loop]
                pcm = pcm.ljust(begin, b"\0") + turn * (2 if loop % 4 else 1); end = len(pcm); assert not end % 4
            else: pcm += bytes(16) # when a sound is over the console goes on with its last value
            if r not in at: at[r] = len(d); d += fours(pcm)
            table.append(f"    {{{r}, {note}, {at[r]}, {len(fours(pcm))}, {begin}, {end}, {round(their_rate(note) / 44100 * 0x8000)}}},")
        d += bytes(-len(d) % BLOCK); most = max(most, len(d))
        (OUT / f"disc/Parts/{n}").write_bytes(d)
        parts.append(f"    {{{len(d)}, {where[0]}, {where[1]}, {where[2]}, {first}, {len(table)}}},")
        print(f"part {n}: {len(code)} bytes of script, {len(d)} in all")
    (OUT / "data.h").write_text("// written by consoles/3do/pack.py\n"
        + "static const struct { s32 size, code, shapes, actors, first, last; } kParts[] = {\n" + "\n".join(parts) + "\n};\n"
        + "static const struct { s32 res, note, at, size, begin, end, rate; } kSounds[] = {\n" + "\n".join(table) + "\n};\n"
        + f"#define PART_BYTES {most}\n"
        + "static const s32 kInverse[] = {0,65536," + ",".join(str(65536 // n) for n in range(2, 1300)) + "};\n")


main()
