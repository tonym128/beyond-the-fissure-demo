"""Shapes made ahead of time for an Amiga with a 68000: their lines, sorted by colour, with nothing that something else covers.

A list: left, top, right, bottom around 0, 0; then for each colour its number and its pieces: lines less 1, the first line,
where 0 is, and two bytes for each line, its left and right end; -1 ends a colour, and another -1 the list.
"""
import collections, multiprocessing, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import bake, shapes

ASIDE = .15 # how much what is only seen off the recorded path counts
POLYGON, LINE, PIECE = 3500, 550, 300 # cycles, about: what a polygon takes and each line of it, and here a piece


def record(lines):
    if not lines: return struct.pack(">4h2h", 999, 0, 999, 0, -1, -1)
    colours, open_ = collections.defaultdict(list), []
    for y in range(min(lines), max(lines) + 1):
        runs = [(l2, min(l2 + 255, r), c) for l, r, c in lines.get(y, ()) for l2 in range(l, r + 1, 256)]; still = []
        for l, r, c in runs:
            for p in open_:
                if p["c"] == c and max(p["hi"], r) - min(p["lo"], l) < 256: open_.remove(p); break
            else: p = dict(c=c, y=y, lo=l, hi=r, runs=[]); colours[c].append(p)
            p["lo"] = min(p["lo"], l); p["hi"] = max(p["hi"], r); p["runs"].append((l, r)); still.append(p)
        open_ = still
    out = bytearray(struct.pack(">4h", min(r[0] for v in lines.values() for r in v), min(lines), max(r[1] for v in lines.values() for r in v), max(lines)))
    for c, pieces in sorted(colours.items()):
        out += struct.pack(">h", c)
        for p in pieces: out += struct.pack(">3h", len(p["runs"]) - 1, p["y"], p["lo"]) + bytes(x - p["lo"] for r in p["runs"] for x in r)
        out += struct.pack(">h", -1)
    return bytes(out) + struct.pack(">h", -1)


def _make(job):
    bank, at, zoom = job; b = bake.Baker(320, 200, 16)
    polygons = [(bank[p + 1] * zoom >> 6) + 1 for p, *_ in b.polygons(bank, at, 0, 0, zoom=zoom)]
    r = record(b.bake(bank, at, 0, 0, zoom)); return r, len(polygons) * POLYGON + sum(polygons) * LINE, len(r) // 2 * LINE


def make(res, parts, actors, keys_file, out, space):
    """[(table, how many)] for each part: with what saves the most for its size, in no more than space[part] bytes."""
    codes = [res[p[1]] for p in parts]; uses = [collections.Counter() for _ in parts]; where = [{d[0]: d for d in bake.draws(c)} for c in codes]
    seen = shapes.uses_of(out, keys_file, codes) + shapes.wandering(out, keys_file, codes)
    for part, q, x, y, size, stretch, n in seen:
        d = where[part].get(q)
        if d and size < 256: uses[part][d[2], d[3], size] += n * (1 if stretch < shapes.ELSEWHERE else ASIDE)
    jobs = {}
    for i, p in enumerate(parts):
        for a, at, size in uses[i]: jobs[(actors(res, p) if a else p[2]), at, size] = None
    with multiprocessing.Pool(4) as pool: made = dict(zip(jobs, pool.map(_make, [(res[r], at, size) for r, at, size in jobs], 16)))
    tables = []
    for i, p in enumerate(parts):
        worth = []
        for (a, at, size), n in uses[i].items():
            r, before, after = made[(actors(res, p) if a else p[2]), at, size]
            if before > after and n > 2: worth.append(((before - after) * n / (len(r) + 8), a << 24 | at << 8 | size, r))
        left, chosen = space[i], []
        for _, key, r in sorted(worth, key=lambda w: (-w[0], w[1])):
            if len(r) + 8 <= left: left -= len(r) + 8; chosen.append((key, r))
        chosen.sort(); at, index, body = len(chosen) * 8, b"", b""
        for key, r in chosen: index += struct.pack(">2I", key, at + len(body)); body += r
        tables.append((index + body + bytes(-len(body) % 4), len(chosen)))
        print(f"part {i}: {len(chosen)} of {len(worth)} shapes made ahead, {len(index + body)} bytes")
    return tables
