#!/usr/bin/env python3
"""Chooses the Game Boy Color's sets of colours: a tile has 4, from one of 8 sets. Writes sets.json, which pack.py reads.

usage: palettes.py        after make test-original, which leaves the recorded games in .dev/engines

For every palette of the game: {its 32 bytes: [the 8 sets, each 4 of its colours]}. Palettes that follow each other over the same picture, as when it
fades or an alarm flashes, get the same sets: then the console only has to change colours, not tiles. A palette that is not in there gets sets from
even() below.
"""
import gzip, itertools, json, sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import numpy as np

HERE = Path(__file__).resolve().parent
OUT = HERE / "sets.json"
SUB = np.array(list(itertools.combinations(range(16), 4)))
SUIT = 0xD24, 0xC24, 0xE24, 0xC22   # the hero's crimson in the light of each place: small, and what everybody looks at
HERO = 24                           # what one of its pixels counts here: with less he is grey on the title, where he is tiny
WEIGHT = np.array([.3, .59, .11])
TILES = 40000


def colours(pal): return np.frombuffer(pal, ">u2").astype(int)
def suit(pal): return np.isin(colours(pal), SUIT)
def dark(pal): return not colours(pal).any()
def rgb(pal): c = colours(pal); return np.stack([c >> 8 & 15, c >> 4 & 15, c & 15], 1).astype(float) * 17
def apart(pal): p = rgb(pal); return ((p[:, None] - p[None]) ** 2 * WEIGHT).sum(2)


def solve(job):
    """The best 8 of the 1820 sets for the tiles seen under each of the palettes."""
    todo = []
    for pal, tiles in job:
        w = np.where(suit(pal), HERO, 1); near = apart(pal)[:, SUB].min(2) * w[:, None]
        u, n = np.unique(tiles, axis=0, return_counts=True); todo.append(((u @ near) * n[:, None] / n.sum()).astype(np.float32))
    E = np.concatenate(todo); best = np.full(len(E), 1e18, np.float32); pick = []
    for _ in range(8): k = int(np.minimum(E, best[:, None]).sum(0).argmin()); pick.append(k); best = np.minimum(best, E[:, k])
    for _ in range(5):
        old = list(pick)
        for i in range(8): o = E[:, [p for j, p in enumerate(pick) if j != i]].min(1); pick[i] = int(np.minimum(E, o[:, None]).sum(0).argmin())
        if old == pick: break
    return SUB[pick].tolist(), float(E[:, pick].min(1).sum()) / len(job)


def even(pal):
    """For a palette nobody has seen in use: neighbours in brightness go together, and each with the darkest and the lightest."""
    o = np.argsort(rgb(pal) @ WEIGHT).tolist(); return [sorted({o[0], *o[a:a + 3]} | set(o[a:a + 4])) [:4] for a in (0, 2, 4, 6, 8, 10, 12)] + [[o[0], o[5], o[10], o[15]]]


def look(name):
    """{palette: tiles seen under it}, {(palette, the next one): how much of the picture stayed}"""
    seen, follow, page, last, k = {}, {}, None, None, 0
    with gzip.open(HERE.parents[1] / ".dev/engines" / name) as f:
        while len(head := f.read(3)) == 3:
            if not head[2]: continue
            page = f.read(32032); pal = page[32000:]; k += 1
            if last and last[0] == pal and k % 4: continue
            b = np.frombuffer(page, np.uint8, 32000).reshape(200, 160)[::2]; b = b >> 4            # every second pixel both ways
            ix = np.concatenate([b, b[-4:]]).reshape(13, 8, 20, 8).transpose(0, 2, 1, 3).reshape(260, 64)
            if last and last[0] != pal:
                s = (last[1] == ix).all(1).mean(); a = follow.setdefault((last[0], pal), []); a.append(s)
            seen.setdefault(pal, []).append(np.stack([(ix == c).sum(1) for c in range(16)], 1).astype(np.uint8)); last = pal, ix
    return seen, follow


def main():
    with ProcessPoolExecutor() as pool:
        seen, follow = {}, {}
        for s, f in pool.map(look, ("trace", "trace-deaths")):
            for p, t in s.items(): seen.setdefault(p, []).extend(t)
            for p, t in f.items(): follow.setdefault(p, []).extend(t)
        rng = np.random.default_rng(1); tiles = {}
        for p, t in seen.items(): t = np.concatenate(t); tiles[p] = t if len(t) <= TILES else t[rng.choice(len(t), TILES, replace=False)]
        group = {p: p for p in tiles}
        def root(p):
            while group[p] != p: p = group[p]
            return p
        for (a, b), s in sorted(follow.items()):
            if (np.median(s) > .7 or len(s) > 5 and np.median(s) > .3) and not dark(a) and not dark(b) and root(a) != root(b): group[root(b)] = root(a) # black would tie all scenes together
        groups = {}
        for p in sorted(tiles): groups.setdefault(root(p), []).append(p)
        alone = dict(zip(tiles, pool.map(solve, [[(p, t)] for p, t in tiles.items()])))
        joint = list(pool.map(solve, [[(p, tiles[p]) for p in g] for g in groups.values()])); out = {}
        for g, (sets, err) in zip(groups.values(), joint):
            single = np.mean([alone[p][1] for p in g])
            if len(g) > 1: print(len(g), "palettes together:", round(err), "off, each by itself", round(single), "" if err < 2 * single + 60 else "-> each by itself")
            for p in g: out[p.hex()] = sets if err < 2 * single + 60 else alone[p][0]
    print(len(out), "palettes,", len({json.dumps(s) for s in out.values()}), "different sets")
    OUT.write_text("{\n" + ",\n".join(f'"{p}": {json.dumps(s, separators=(",", ":"))}' for p, s in sorted(out.items())) + "\n}\n")


if __name__ == "__main__": main()
