#!/usr/bin/env python3
"""Lays the game's data out for the Game Gear or the Master System: pack.py ORIGINAL_DIR OUT_DIR KEYS_FILE SYMBOLS gg|sms [replay].
SYMBOLS is the engine's list of names, from a first pass. Writes data.h, or with SYMBOLS the cartridge's banks."""
import importlib.util, re, struct, sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("original", HERE.parent / "megadrive/pack.py") # reads the game's files
G = importlib.util.module_from_spec(spec); spec.loader.exec_module(G)
sys.path[:0] = [str(HERE), str(HERE.parent), str(G.ROOT / "tools")]
import numpy as np
import bake, columns, script, shapes, sound
from port_to_original import their_rate
OUT, KEYS, GG, REPLAY = G.OUT, sys.argv[3], sys.argv[5] == "gg", "replay" in sys.argv
W, H = 160, 100
baker = bake.Baker(W, H)
baker.kx = baker.ky = [v >> 1 for v in range(-1024, 2048)] # two pixels of the original are one: rounded, it would all be off by a quarter
FAR = 960 # pixels from a shape's 0, 0: beyond that it is off the picture wherever it is drawn


def drawn(job):
    """A shape's lines, for each size there is of it."""
    data, shape, place, moves, sizes = job; out = {}
    for z, (x, y) in sizes.items(): # what moves is drawn where it was seen: something large can have its 0, 0 far off the picture
        x &= ~1; y &= ~1
        try: l = baker.bake(data, shape, *((x, y) if moves else place), z)
        except IndexError: continue # larger than the tables: only wandering leads to it, and the next smaller one is as good
        if moves:
            if l and max(l) - min(l) > 254: l = {k: r for k, r in l.items() if -77 <= k <= 177} # as many lines as a record holds, around the picture
            x >>= 1; y >>= 1; l = {k - y: [(a - x, b - x, c) for a, b, c in r] for k, r in l.items()}
        out[z] = {y: [(max(a, -FAR), min(b, FAR), c) for a, b, c in r if b >= -FAR and a <= FAR] for y, r in l.items()} if moves else baker.clip(l)
        out[z] = {y: r for y, r in out[z].items() if r}
    return out


def nearest(tables):
    """[(up to which size, its table's bank and address)]"""
    z = sorted(tables); return [((a + b) // 2, *tables[a]) for a, b in zip(z, z[1:] + [z[-1]])]


def main():
    OUT.mkdir(parents=True, exist_ok=True); res = G.resources(); codes = [res[p[1]] for p in G.PARTS]
    names = {m[1]: int(m[2], 16) for m in re.finditer(r"^DEF (\w+) 0x([0-9A-Fa-f]+)", Path(sys.argv[4]).read_text(), re.M)} if sys.argv[4] != "-" else None
    size = 32 if GG else 16; cart = columns.Cartridge(1)
    def palettes(raw): # 32 of 16 colours
        rgb = [(c >> 8 & 15, c >> 4 & 15, c & 15) for c in struct.unpack(">512H", raw)]
        if GG: return b"".join(struct.pack("<H", b << 8 | g << 4 | r) for r, g, b in rgb)
        t = lambda v: (v * 3 + 7) // 15 # the nearest of its 4 steps. Moving a scene's colours apart from each other was tried: they no longer looked like the scene
        return bytes(t(b) << 4 | t(g) << 2 | t(r) for r, g, b in rgb)
    pal = {n: cart.put(palettes(res[n][:1024])) for n in sorted({p[0] for p in G.PARTS})}
    runs = [(int(a), int(b)) for a, b in re.findall(r"\{(\d+),(\d+)\}", Path(KEYS).read_text())] + [(0, 0)]
    replay = cart.put(struct.pack(f"<{2 * len(runs)}H", *(v for r in runs for v in r))) if REPLAY else (0, 0)
    sounds, number = [], {}
    for r, note in sorted(set().union(*(G.sounds(c) for c in codes))):
        if r not in res: continue
        d = res[r]; length, loop = (2 * v for v in struct.unpack(">HH", d[:4])); x = np.frombuffer(d[8:8 + length + loop], np.int8).astype(float)
        if length and loop: x = np.concatenate([x[:length], np.tile(x[length:], 1)])
        number[r, note] = len(sounds); sounds.append(cart.put(sound.convert(x, their_rate(note), bool(loop))))
    where = [(0, 0)] * len(G.PARTS)
    if names:
        segment = [{False: p[2], True: G.actors(res, p)} for p in G.PARTS]; draws = [bake.draws(c) for c in codes]
        key_at = {(i, d[0]): (segment[i][d[2]], d[3], d[4], d[5]) for i in range(len(draws)) for d in draws[i]}; sizes = {k: {k[3]: (0, 0)} for k in key_at.values() if k[3] is not None}
        often = {}
        for part, at, x, y, z, stretch, n in shapes.uses_of(OUT, KEYS, codes) + shapes.wandering(OUT, KEYS, codes):
            k = key_at[part, at]; often[k, z] = often.get((k, z), 0) + n * (1 if stretch < shapes.ELSEWHERE else .01)
            if 0 < z < 1100 and (k[3] is None or z == k[3]) and not k[2] and -1000 < x < 1900 and -1000 < y < 1900: # the place nearest to the picture's middle
                s = sizes.setdefault(k, {}); far = lambda p: abs(p[0] - 160) + abs(p[1] - 100)
                if s.get(z, (0, 0)) == (0, 0) or far((x, y)) < far(s[z]): s[z] = x, y
            elif 0 < z < 1100 and k[3] is None: sizes.setdefault(k, {}).setdefault(z, k[2] or (0, 0))
        for k in key_at.values():
            if k not in sizes: sizes[k] = {64: (0, 0)}
            if k[3] is None: # sizes that nobody could tell apart are one
                keep = []
                for z in sorted(sizes[k], key=lambda z: (-often.get((k, z), 0), z)): # those seen most come first
                    if all(max(z, o) > min(z, o) * (1.06 if often.get((k, z), 0) >= 1 else 1.15) for o in keep): keep.append(z)
                sizes[k] = {z: sizes[k][z] for z in keep}
        keys = sorted(sizes, key=str); record = {}
        with ProcessPoolExecutor() as pool: made = list(pool.map(drawn, [(res[k[0]], k[1], k[2], not k[2] or k[3] is None, sizes[k]) for k in keys], chunksize=16))
        for k, by_size in zip(keys, made):
            if k[2] and k[3] is not None: # in its one place
                l = by_size[k[3]]; record[k] = ("put", *cart.put(cart.record(l))) if l else ("none", 0, 0)
                continue
            tables = {z: columns.mover(cart, l) for z, l in by_size.items()}
            record[k] = ("move", *tables[k[3]]) if k[3] is not None else ("zoom", *cart.put(bytes([len(tables)]) + b"".join(struct.pack("<HBH", *t) for t in nearest(tables))))
        for i, code in enumerate(codes):
            def shape(at): return number.get(at[1:], 0) if isinstance(at, tuple) else record[key_at[i, at]]
            where[i] = script.translate(code, names, shape)(cart)
    (OUT / "data.h").write_text("// written by consoles/sms/pack.py\n" + f"enum {{ COLOUR_BYTES = {size}, REPLAY_BANK = {replay[0]}, REPLAY_AT = {replay[1]} }};\n"
        + "static const struct { unsigned char pal_bank; unsigned pal; unsigned char bank; unsigned at; } parts[] = {\n" + "".join(f"    {{{pal[p[0]][0]}, {pal[p[0]][1]}, {w[0]}, {w[1]}}},\n" for p, w in zip(G.PARTS, where)) + "};\n"
        + "static const struct { unsigned char bank; unsigned at; } sounds[] = {" + ", ".join(f"{{{b}, {a}}}" for b, a in sounds) + "};\n")
    if names:
        data = b"".join(bytes(b) + b"\xFF" * (0x4000 - len(b)) for b in cart.banks[1:]); (OUT / "banks.bin").write_bytes(data)
        print(f"{len(cart.banks)} banks, {sum(map(len, cart.banks)) // 1024} KB used")


if __name__ == "__main__": main()
