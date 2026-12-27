#!/usr/bin/env python3
"""Lays the game's data out for the Amiga: pack.py ORIGINAL_DIR OUT_DIR [KEYS SPACE SOUND]. One file a part, read in one go.

A file: 10 long words (sizes of palettes, code, shapes, actors; where the sounds' table is, how many; bytes of sound; how many shapes made ahead, and
their bytes; 0), those four,
the table (resource, note, period, words, words that repeat, 0, where), the shapes made ahead (ready.py; only with KEYS SPACE), and the sounds, which go to the memory the sound chip reads."""
import importlib.util, struct, sys
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parent.parent.parent
SRC, OUT = Path(sys.argv[1]), Path(sys.argv[2])
spec = importlib.util.spec_from_file_location("megadrive_pack", ROOT / "consoles/megadrive/pack.py")
md = importlib.util.module_from_spec(spec); spec.loader.exec_module(md)
sys.path.insert(0, str(ROOT / "tools"))
from port_to_original import THEIR_PERIODS
FASTEST = 124 # the shortest period the chip can keep up with


def sounds(res, code, slowest):
    """slowest: {sound: the shortest period it may have}. Also gives {sound: (bytes, period)}."""
    table, sound, made, sizes = [], bytearray(4), {}, {}
    for r, note in sorted(md.sounds(code)):
        if r not in res: continue
        d = res[r]; first, loop = struct.unpack(">HH", d[:4]); x = d[8:8 + 2 * (first + loop)]; period = THEIR_PERIODS[note]; fastest = max(FASTEST, slowest.get((r, note), 0))
        if period < fastest:
            a = np.frombuffer(x, np.int8).astype(float); scale = period / fastest; width = 1 / scale
            if width > 1.3: # what is too high for the new rate would come back as noise
                k = np.sinc(np.arange(-int(4 * width), int(4 * width) + 1) / width); k *= np.hanning(len(k) + 2)[1:-1]; a = np.convolve(np.pad(a, len(k) // 2, "edge"), k / k.sum(), "valid")
            first, loop = round(first * scale), round(loop * scale); n = 2 * (first + loop)
            x = np.clip(np.round(np.interp(np.arange(n) * len(a) / n, np.arange(len(a)), a)), -127, 127).astype(np.int8).tobytes(); period = fastest
        sizes[r, note] = len(x), period
        if x not in made: made[x] = len(sound); sound += x
        table.append(struct.pack(">6HI", r, note, period, first + loop, loop, 0, made[x]))
    return table, sound, sizes


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    res, most = md.resources(), [0, 0]
    ahead = [(b"", 0)] * len(md.PARTS)
    if len(sys.argv) > 3: # KEYS SPACE: for a 68000, shapes made ahead of time
        import ready
        ahead = ready.make(res, md.PARTS, md.actors, sys.argv[3], OUT, [int(sys.argv[4])] * len(md.PARTS))
    for i, p in enumerate(md.PARTS):
        body = [res[p[0]][:1024], res[p[1]], res[p[2]], res[md.actors(res, p)]] # behind the palettes they still count from the start
        body = [b + bytes(-len(b) % 4) for b in body]
        slowest = {}
        while True: # all in the room there is, by playing those slower that take the most of it
            table, sound, sizes = sounds(res, res[p[1]], slowest)
            if len(sys.argv) < 6 or len(sound) <= int(sys.argv[5]): break
            k = max(sizes, key=lambda k: sizes[k][0] / sizes[k][1]); slowest[k] = int(sizes[k][1] * 1.05) + 1
        if slowest: print(f"part {i}: {len(slowest)} of {len(sizes)} sounds slower, the slowest at {3546895 // max(slowest.values())} a second; {len(sound)} bytes")
        rest = b"".join(body); most = [max(most[0], len(rest) + len(table) * 16 + len(ahead[i][0])), max(most[1], len(sound))]
        head = struct.pack(">10I", *map(len, body), len(rest), len(table), len(sound), ahead[i][1], len(ahead[i][0]), 0)
        (OUT / f"part{i}").write_bytes(head + rest + b"".join(table) + ahead[i][0] + bytes(sound))
    (OUT / "sizes.h").write_text(f"enum {{ MOST_DATA = {most[0]}, MOST_SOUND = {most[1]} }};\n")
    print("largest part:", *most)


if __name__ == "__main__": main()
