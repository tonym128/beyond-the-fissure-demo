#!/usr/bin/env python3
"""Lays the game out for the NES: pack.py ORIGINAL_DIR WORK_DIR KEYS_FILE SYMBOLS TRACE.gz [replay].
SYMBOLS is the engine's list of names (from ld65), or - for a first pass, which only writes data.inc."""
import gzip, pickle, re, struct, sys, collections, hashlib
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import numpy as np

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent), str(HERE.parent.parent / "tools")]
import baked, bake, cartridge, colours, script, sound
from port_to_original import their_rate
W, H, TOP = baked.W, baked.H, baked.TOP
ROM_BANKS = 126                         # and two for the engine


def solved(job): return colours.solve(colours.rgb16(job[0]), job[1])
def cut(job): return {p: {c: cartridge.column(ls) for c, ls in cartridge.columns(job[0], p).items()} for p in job[1]}


def all_ways(shapes, work):
    """[(lines, ways)] -> [{way: columns}], kept for the next time: only what is new is worked out."""
    code = (HERE / "cartridge.py").read_text(); code = code[code.index("MASKS"):code.index("class Cartridge")]
    marks = [hashlib.sha256(repr((code, sorted(l.items()), w)).encode()).digest() for l, w in shapes]; keep = work.parent / "ways.pickle"
    known = pickle.loads(keep.read_bytes()) if keep.exists() else {}; new = {m: j for m, j in zip(marks, shapes) if m not in known}
    if new:
        with ProcessPoolExecutor(8) as pool: known.update(zip(new, pool.map(cut, new.values(), chunksize=8)))
        known = {m: known[m] for m in marks}; keep.write_bytes(pickle.dumps(known))
    return [known[m] for m in marks]


def scenes(G, res, codes, trace, work):
    """{palette resource: 32 records}, each: 13 colours; 16 bytes: which of a set's four each of the 16 colours is, two bits a set; 32 of weights."""
    raw = Path(trace).read_bytes(); mark = hashlib.sha256(raw + (HERE / "colours.py").read_bytes() + b"".join(res[k] for k in sorted({p[0] for p in G.PARTS}))).hexdigest(); keep = work / "colours.pickle"
    if keep.exists():
        d = pickle.loads(keep.read_bytes())
        if d[0] == mark: return d[1]
    raw = np.frombuffer(gzip.decompress(raw), np.uint8); at, now, old, tiles, follow = 0, None, None, {}, collections.Counter(); last = None
    while at + 3 <= len(raw):
        part, shown = int(raw[at]) | int(raw[at + 1]) << 8, raw[at + 2]; at += 3
        if not shown: continue
        key = bytes(raw[at + 32000:at + 32032]); pic = (raw[at:at + 32000].reshape(200, 160) >> 4)[::2][TOP:TOP + H]; at += 32032
        if old is not None and key == last and np.array_equal(pic, old): continue
        if last is not None and key != last and (pic == old).mean() > .6: follow[last, key] += 1
        t = pic.reshape(12, 8, 20, 8).transpose(0, 2, 1, 3).reshape(240, 64); h = np.stack([(t == c).sum(1) for c in range(16)], 1).astype(np.uint8)
        s = tiles.setdefault(key, collections.Counter())
        for r in h: s[r.tobytes()] += 1
        old, last = pic, key
    raws = sorted(tiles, key=lambda k: (-sum(tiles[k].values()), k)); L = {k: colours.lab(colours.rgb16(k)) for k in raws}
    HW = {k: (np.array([np.frombuffer(t, np.uint8) for t in tiles[k]], float) ** .7, np.array(list(tiles[k].values()), float) ** .4) for k in raws}
    with ProcessPoolExecutor(8) as pool: best = dict(zip(raws, pool.map(solved, [(k, tiles[k]) for k in raws])))
    # A palette that follows another over the same picture keeps its sets if that is about as good: then only the colours are sent.
    out, sets, near = {}, {}, collections.defaultdict(set)
    for a, b in follow: near[a].add(b); near[b].add(a)
    for k in raws:
        err, s = best[k]; lut, bad = colours.tables(L[k], s); own, _, _ = colours.error(L[k], s, lut, *HW[k])
        for o in sorted(near[k]):
            if o not in sets: continue
            s2 = colours.fitted(L[k], sets[o][0], sets[o][1], *HW[k]); e2, _, _ = colours.error(L[k], s2, sets[o][1], *HW[k])
            if e2 < own * 1.12 + .004: sets[k] = s2, sets[o][1], sets[o][2]; break
        else: sets[k] = s, lut, colours.packed(L[k], s, lut, bad, sum(np.frombuffer(t, np.uint8).astype(float) * n for t, n in tiles[k].items()))
    where = {}                          # also for those nobody has seen
    for p in G.PARTS:
        r = p[0]; pals = [bytes(res[r][32 * i:32 * i + 32]) for i in range(32)]; seen = [k for k in dict.fromkeys(pals) if k in tiles]
        for i, k in enumerate(pals):
            if k not in sets:
                a = colours.lab(colours.rgb16(k)); g = min(seen, key=lambda q: np.abs(L[q] - a).sum()); s2 = colours.fitted(a, sets[g][0], sets[g][1], *HW[g]); sets[k] = s2, sets[g][1], sets[g][2]
            where[r, i] = k
    out = {q: (colours.codes(sets[k][0]), sets[k][2]) for q, k in where.items()}; groups = {v[2] for v in sets.values()}; out['raw'] = {k: (colours.codes(v[0]), v[2]) for k, v in sets.items()}
    print(len(tiles), "palettes seen,", len(groups), "sets of tables"); keep.write_bytes(pickle.dumps((mark, out))); return out


def main():
    G = baked.original(sys.argv[1], sys.argv[2]); work = Path(sys.argv[2]); keys_file = sys.argv[3]; names = None
    if sys.argv[4] != "-": names = {m[2]: int(m[1], 16) for m in re.finditer(r"^al ([0-9A-F]+) \.(\w+)", Path(sys.argv[4]).read_text(), re.M)}
    res, codes, record, key_at, often, lies = baked.baked(G, work, keys_file); cart = cartridge.Cartridge(ROM_BANKS)
    pal = scenes(G, res, codes, sys.argv[5], work); cols, luts, tables = {}, {}, {}
    for r in sorted({p[0] for p in G.PARTS}):
        t = b""
        for i in range(32):
            c, lut = pal[r, i]; luts.setdefault(lut, len(luts)); bank, at = cart.put(lut); t += c + bytes([luts[lut], bank, at & 255, at >> 8])
        tables[r] = cart.put(t)
    runs = [(int(a), int(b)) for a, b in re.findall(r"\{(\d+),(\d+)\}", Path(keys_file).read_text())] + [(0, 0)]
    replay = cart.put(struct.pack(f"<{2 * len(runs)}H", *(v for q in runs for v in q))) if "replay" in sys.argv else (0, 0)
    sounds, number, music = [], {}, []
    for r, note in sorted(set().union(*(G.sounds(c) for c in codes))):
        if r not in res: continue
        d = res[r]; length, loop = (2 * v for v in struct.unpack(">HH", d[:4])); x = np.frombuffer(d[8:8 + length + loop], np.int8).astype(float)
        number[r, note] = len(sounds); sounds.append(cart.put(sound.convert(x, their_rate(note), bool(loop)))); music.append(int(sound.long(x, their_rate(note), bool(loop))))
    where = [(0, 0)] * len(G.PARTS)
    if names:
        made = {}
        for k, by in record.items():
            moves = not (k[2] and k[3] is not None); made[k] = {}
            for z, l in by.items():
                if not l: made[k][z] = None; continue
                down = 0
                if moves and (min(l) < -128 or max(l) > 126): down = min(l) + 128; l = {y - down: q for y, q in l.items() if y - down <= 126}
                made[k][z] = down, l, {}
        every = [(k, z) for k, by in made.items() for z, m in by.items() if m]
        ready = dict(zip(every, all_ways([(made[k][z][1], (0,) if k[2] and k[3] is not None else tuple(range(8))) for k, z in every], work)))
        def way(k, z, p): return ready[k, z][p]
        need, wide = [], 0                       # one way for each; then those that are seen, the most for their size first
        for k, by in made.items():
            moves = not (k[2] and k[3] is not None)
            for z, m in by.items():
                if m is None: continue
                if not moves: m[2][0] = way(k, z, 0); continue
                p = max(range(8), key=lambda p: (lies.get((k, z, p), 0), p == 4)); m[2][p] = way(k, z, p)
                
                if max(len(way(k, z, q)) for q in range(8)) > 42: wide += 1; continue      # a record's size is one byte
                need += [(k, z, q) for q in range(8) if q != p]
        kind = {k: ("put" if k[3] is not None and by[k[3]] else "none") if k[2] and k[3] is not None else "move" if k[3] is not None else "zoom" for k, by in made.items()}
        def hides(l): return len(l) == H and all(sum(min(b, W - 1) - max(a, 0) + 1 for a, b, c in r if b >= 0 and a < W) >= W and all(c < 16 for _, _, c in r) for r in l.values())
        for k in kind:
            if kind[k] == "put" and hides(record[k][k[3]]): kind[k] = "put all"
        print(sum(v == "put all" for v in kind.values()), "shapes hide everything")
        first = len(cart.banks); cart.open.clear()      # the scripts' own banks; their size does not depend on where the shapes are
        def scripts(to, known):
            out = []
            for i, code in enumerate(codes):
                if i and codes[i] == codes[i - 1]: out.append(out[-1]); continue
                def shape(at): return number.get(at[1:], 0) if isinstance(at, tuple) else (kind[key_at[i, at]], *known.get(key_at[i, at], (0x80, 0x8000)))
                out.append(script.translate(code, names, shape)(to))
            return out
        where = scripts(cart, {}); own = [len(b) for b in cart.banks[first:]]; print("scripts:", sum(own) // 1024, "KB in", len(own), "banks")
        cost = lambda w_: sum(len(d) for _, _, d in w_.values()) + 6 * len(w_)
        value = {q: (lies.get(q, 0) + .02 * often.get(q[:2], 0) + .001) / (1 + cost(way(*q))) for q in need}
        need.sort(key=lambda q: (-value[q], str(q)))
        base = {k: {z: dict(m[2]) if m else None for z, m in by.items()} for k, by in made.items()}
        def laid(many):
            """All shapes, with the first many of the ways that are not needed but wanted; raises an error if they do not fit."""
            c = cartridge.Cartridge(ROM_BANKS); c.banks = [bytearray(b) for b in cart.banks]; c.known = dict(cart.known); c.open = [n for n, b in enumerate(c.banks) if len(b) < cartridge.BANK - 12]
            has = {k: {z: dict(m) if m is not None else None for z, m in by.items()} for k, by in base.items()}
            for k, z, p in need[:many]: has[k][z][p] = way(k, z, p)
            def mover(k, z):
                ways = has[k][z]
                if ways is None: return c.put(bytes([0, 0, 0]) + bytes(8) + b"\0")
                there = sorted(ways); size_ = 1 + 6 * max(len(ways[p]) for p in there)
                return c.put(struct.pack("<h", made[k][z][0]) + bytes([size_ if len(there) > 1 else 0]) + bytes(there.index(min(there, key=lambda q: abs(p - q))) for p in range(8)) + b"".join(c.record(ways[p]).ljust(size_, b"\0") for p in there))
            shapes = {}
            for k, by in sorted(made.items(), key=lambda x: str(x[0])):
                if kind[k][:3] == "put": shapes[k] = c.put(c.record(has[k][k[3]][0]))
                elif kind[k] == "move": shapes[k] = mover(k, k[3])
                elif kind[k] == "zoom": z = sorted(by); shapes[k] = c.put(bytes([len(z)]) + b"".join(struct.pack("<HBH", (a + b) // 2, *mover(k, a)) for a, b in zip(z, z[1:] + [z[-1]])))
            return c, shapes
        low, high, best = 0, len(need) + 1, None
        while high - low > max(8, len(need) // 200):
            mid = (low + high) // 2
            try: best = laid(mid); low = mid
            except OverflowError: high = mid
        cart, shapes = best or laid(0); seen = [q for q in need if lies.get(q, 0) >= 1]
        print(f"shapes: {low} of {len(need)} further ways, {sum(lies.get(q, 0) >= 1 for q in need[:low])} of {len(seen)} that the recorded run shows; {wide} very wide ones have only one")
        again = cartridge.Cartridge(ROM_BANKS); again.banks = [bytearray() for _ in range(first)]; assert scripts(again, shapes) == where
        for n, long in enumerate(own): assert len(again.banks[first + n]) == long; cart.banks[first + n][:long] = again.banks[first + n]
    line = lambda name, v: f"{name}: .byte " + ",".join(str(x) for x in v) + "\n"
    (work / "data.inc").write_text("; written by consoles/nes2/pack.py\n" + f"REPLAY_BANK = {replay[0]}\nREPLAY_AT = {replay[1]}\n"
        + line("part_pal_bank", [tables[p[0]][0] for p in G.PARTS]) + line("part_pal_lo", [tables[p[0]][1] & 255 for p in G.PARTS]) + line("part_pal_hi", [tables[p[0]][1] >> 8 for p in G.PARTS])
        + line("part_bank", [w[0] for w in where]) + line("part_lo", [w[1] & 255 for w in where]) + line("part_hi", [w[1] >> 8 for w in where])
        + line("sound_bank", [s[0] for s in sounds]) + line("sound_lo", [s[1] & 255 for s in sounds]) + line("sound_hi", [s[1] >> 8 for s in sounds]) + line("sound_long", music))
    (work / "banks.bin").write_bytes(b"".join(bytes(b).ljust(cartridge.BANK, b"\xFF") for b in cart.banks).ljust(ROM_BANKS * cartridge.BANK, b"\xFF"))
    print(len(cart.banks), "banks,", cart.used() // 1024, "KB used,", len(luts), "colour tables,", len(sounds), "sounds,", sum(music), "of them music")


if __name__ == "__main__": main()
