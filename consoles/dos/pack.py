#!/usr/bin/env python3
"""Lays the game's data out for DOS: pack.py ORIGINAL_DIR OUT_DIR MOST [cga|text]. One file a part, PART1.DAT to PART8.DAT, of at most MOST bytes in memory.

A file: the sizes of code, shapes and actors in 16 bytes, how many sounds, the bytes of sound; 32 palettes for EGA, for EGA with 64 colours
and for VGA, or those for CGA (its set, the ground, and four dots for every colour), or those for text; the table of the sounds (resource, note, rate, where, size, how far back it goes on at its end, 0 for not); and all of these."""
import importlib.util, json, struct, sys
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parent.parent.parent
SRC, OUT, MOST, KIND = Path(sys.argv[1]), Path(sys.argv[2]), int(sys.argv[3]), "".join(sys.argv[4:])
spec = importlib.util.spec_from_file_location("megadrive_pack", ROOT / "consoles/megadrive/pack.py")
md = importlib.util.module_from_spec(spec); spec.loader.exec_module(md)
sys.path.insert(0, str(ROOT / "tools"))
from port_to_original import their_rate
FASTEST = 10000 # what is played: more would not be heard


def sounds(res, code, slowest):
    table, sound, made, sizes = [], bytearray(), {}, {}
    for r, note in sorted(md.sounds(code)):
        if r not in res: continue
        d = res[r]; first, loop = (2 * v for v in struct.unpack(">HH", d[:4])); a = np.frombuffer(d[8:8 + first + loop], np.int8).astype(float)
        rate = their_rate(note); to = min(rate, slowest.get((r, note), FASTEST))
        if to < rate:
            width = rate / to
            if width > 1.05: # what is too high for the new rate would come back as noise
                k = np.sinc(np.arange(-int(4 * width), int(4 * width) + 1) / width); k *= np.hanning(len(k) + 2)[1:-1]
                a = np.convolve(np.pad(a, len(k) // 2, "wrap" if loop and not first else "edge"), k / k.sum(), "valid")
            first, loop = round(first / width), round(loop / width); n = first + loop
            a = np.interp(np.arange(n) * len(a) / n, np.arange(len(a)), a)
        x = np.clip(np.round(a), -127, 127).astype(np.int8).tobytes(); sizes[r, note] = len(x), to
        if x not in made: made[x] = len(sound); sound += x + x[first:first + 16].ljust(16, b"\0") # a step can go a little over the end
        table.append(struct.pack("<HBBHHIII", r, note, 0, round(to), 0, made[x], len(x), loop))
    return table, sound, sizes


def main():
    OUT.mkdir(parents=True, exist_ok=True); res = md.resources(); whole = lambda b: b + bytes(-len(b) % 16)
    chosen = json.loads((ROOT / "tools/ega_palettes.json").read_text())
    for i, p in enumerate(md.PARTS):
        if not i: continue
        pal = res[p[0]][:1024].ljust(1024, b"\0"); ega = bytes(pal and res[p[0]][1024 + k * 2] >> 4 for k in range(512)); better = b""
        for n in range(32):
            hx = chosen["64"].get(str(i), {}).get(pal[n * 32:n * 32 + 32].hex())
            better += bytes.fromhex(hx) if hx else bytes(16)
        body = [whole(res[p[1]]), whole(res[p[2]]), whole(res[md.actors(res, p)])] # behind the palettes they still count from the start
        slowest = {}
        while True: # all in the room there is, by playing those slower that take the most of it
            table, sound, sizes = sounds(res, res[p[1]], slowest)
            if sum(map(len, body)) + len(sound) <= MOST: break
            k = max(sizes, key=lambda k: sizes[k][0] * sizes[k][1]); slowest[k] = sizes[k][1] * .95
        head = struct.pack("<4HI", *(len(b) // 16 for b in body), len(table), len(sound))
        vga = struct.pack("<512H", *struct.unpack(">512H", pal))
        colours = ega + better + vga
        if KIND == "text": # which character has the shape of an edge; for every colour a character and its two colours; and the solid ones
            text = json.loads((ROOT / "tools/text_palettes.json").read_text()); colours = bytes(text["edge"])
            for n in range(32):
                p = text[str(i)].get(pal[n * 32:n * 32 + 32].hex(), {"fill": [[32, 0, 0]] * 16, "solid": "0" * 16})
                colours += b"".join(struct.pack("<H", b << 12 | f << 8 | ch) for ch, f, b in p["fill"]) + bytes(int(c, 16) for c in p["solid"])
        if KIND == "cga":
            patterns, colours = json.loads((ROOT / "tools/cga_palettes.json").read_text())[str(i)], b""
            for n in range(32):
                which, ground, dots = patterns.get(pal[n * 32:n * 32 + 32].hex(), (0, 0, "0" * 64))
                colours += bytes([which, ground, *(int(dots[k:k + 4], 4) for k in range(0, 64, 4))])
        (OUT / f"PART{i}.DAT").write_bytes(head + colours + b"".join(table) + b"".join(body) + sound)
        print(f"part {i}: {sum(map(len, body)) + len(sound)} bytes in memory; {len(slowest)} of {len(sizes)} sounds slower" + (f", the slowest at {min(slowest.values()):.0f} a second" if slowest else ""))


if __name__ == "__main__": main()
