"""NES v3: everything the game shows, as tiles. bake(R, KEYS) gives a World, of which cartridge.py makes the banks."""
import collections, hashlib, itertools, pickle, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
import record, colours, scenery
from scenery import FILM, LAYERS, LIGHT, NOTHING, SMALL, SPRITE, STAMP, cells, live
BITS = 1 << np.arange(7, -1, -1)
MOST = 4500                             # cells of a layer's pictures
EVERY = 4                               # a film's pictures are this many ticks apart: 12 and a half a second
# The NES's colours for each of the game's 16, chosen by hand where the choice by numbers does not look right; by the game's own colours
HAND = {"1c1018": [0x0F, 0x07, 0x06, 0x08, 0x17, 0x27, 0x37, 0x37, 0x07, 0x17, 0x16, 0x18, 0x27, 0x37, 0x20, 0x20],
        "100818": [0x0F, 0x0F, 0x06, 0x0F, 0x04, 0x05, 0x16, 0x26, 0x0F, 0x04, 0x16, 0x05, 0x16, 0x26, 0x27, 0x37]}


def hexes(rgb): return "%02x%02x%02x" % tuple(int(v) for v in rgb)


def look(rgb):
    """What each of the game's 16 colours is on the NES."""
    h = [HAND[k] for k in HAND if all(abs(int(k[i:i + 2], 16) - int(rgb[0][i // 2])) < 17 for i in (0, 2, 4)) and np.abs(rgb.astype(int)[5] - {"1c1018": (0xd9, 0xa6, 0x62), "100818": (0x8c, 0x4c, 0x64)}[k]).max() < 17]
    if h: return h[0]
    L = colours.lab(rgb); out = []
    for i in range(16):
        d = np.sqrt(((L[i] - colours.LAB[colours.USE]) ** 2 * [1.2, 1, 1]).sum(1)); c = colours.USE[int(d.argmin())]; out.append(0x0F if L[i][0] < .17 else 0x20 if c == 0x30 else c)
    return out


class Colours:
    """Four sets of three beside black, for some pictures; and what they make of a tile."""
    def __init__(self, rgb, counts, lit=False):
        """counts: {pixels of each of 16 colours in a tile, as bytes: how often}"""
        self.look = L_ = look(rgb); there = sorted(set(L_) - {0x0F}); self.codes = [0x0F] + there; at = {c: i for i, c in enumerate(self.codes)}; self.to = to = np.array([at[c] for c in L_])
        L = colours.LAB[self.codes]; d = np.sqrt(((L[:, None] - L[None]) ** 2).sum(2)); self.d = d = d + 2 * d * d; n = len(self.codes)
        top = sorted(counts.items(), key=lambda t: (-t[1], t[0]))[:4000]; c = collections.Counter()
        for k, w in top: c[np.bincount(to, weights=np.frombuffer(k, np.uint8), minlength=n).astype(np.uint8).tobytes()] += w
        H = np.array([np.frombuffer(k, np.uint8) for k in c], float) ** .6; w = np.array(list(c.values()), float) ** .5
        while n < 4: self.codes.append(0x0F); n += 1; d = np.pad(d, ((0, 1), (0, 1)), mode="edge"); self.d = d; H = np.pad(H, ((0, 0), (0, 1)))
        if lit:                              # half of the sets are the other half in the light: the same tiles serve both
            dark = [i for i in range(1, 8)]; trios = list(itertools.combinations(dark, 3)); best = None
            G = np.array([np.frombuffer(k, np.uint8) for k, _ in top], float) ** .6; gw = np.array([v for _, v in top], float) ** .5; C = np.zeros((len(G), 2, len(trios)))
            for m, t in enumerate(trios):
                for q in (0, 1): s = [to[0], *(to[c | 8 * q] for c in t)]; C[:, q, m] = G @ d[to][:, s].min(1)
            for a in range(len(trios)):
                for b in range(a + 1):
                    e = gw @ np.minimum(np.minimum(C[:, 0, a], C[:, 1, a]), np.minimum(C[:, 0, b], C[:, 1, b]))
                    if best is None or e < best[0]: best = e, a, b
            sets = [(0, *(int(to[c | 8 * q]) for c in trios[k])) for q in (0, 1) for k in best[1:]]
        else:
            trios = [(0, *t) for t in itertools.combinations(range(1, n), 3)]; C = np.stack([H @ d[:, t].min(1) for t in trios], 1); best = None; rng = np.random.default_rng(1)
            for _ in range(20):
                s = list(rng.choice(len(trios), 4, len(trios) < 4)); last = 1e30
                while True:
                    for q in range(4): others = C[:, [s[k] for k in range(4) if k != q]].min(1); total = w @ np.minimum(C, others[:, None]); s[q] = int(total.argmin())
                    if total.min() >= last: break
                    last = total.min()
                if best is None or last < best[0]: best = last, list(s)
            sets = [trios[k] for k in best[1]]
        self.lit = lit; self.sets = sets; self.lut = np.array([[int(d[to[c], list(t)].argmin()) for c in range(16)] for t in sets]); self.bad = np.array([[d[to[c], list(t)].min() for c in range(16)] for t in sets]); self.used = np.zeros((4, 16))

    def convert(self, t):
        """t: n x 64 colours -> n x 16 bytes of tiles, n sets"""
        n = np.zeros((len(t), 16)); np.add.at(n, (np.arange(len(t))[:, None], t), 1); q = (n @ self.bad.T).argmin(1); v = self.lut[q[:, None], t].reshape(-1, 8, 8); return np.concatenate([(v & 1) @ BITS, (v >> 1) @ BITS], 1).astype(np.uint8), q, n

    def values(self, rgb, base):
        """The 12 colours of the four sets for another of the game's palettes."""
        out = []; same = np.abs(rgb.astype(int) - base.astype(int)).max() < 4; L = colours.lab(rgb)
        for q, s in enumerate(self.sets):
            for k in (1, 2, 3):
                own = self.codes[s[k]] if s[k] < len(self.codes) else 0x0F
                if same: out.append(own); continue
                g = [c for c in range(16) if self.lut[q][c] == k]; w = self.used[q][g] + 1e-6 if g else []
                if not g: out.append(own); continue
                m = (L[g] * w[:, None]).sum(0) / w.sum(); d = np.sqrt(((m - colours.LAB[colours.USE]) ** 2).sum(1)); c = colours.USE[int(d.argmin())]; out.append(0x0F if m[0] < .17 else c)
        return out


class Picture: __slots__ = ("place", "tiles", "sets", "weight")        # what differs from the scene's own: cells (row * width + column), n x 16 bytes, sets


def differs(p, base):
    """The cells where they differ, and what is there."""
    a, b = cells(p), cells(base); k = np.flatnonzero((a != b).any(1)); return k, a[k]


def spread(entries, tol):
    """[(times, feature, index)], the most frequent first: which are kept, and which of the kept ones stands for each."""
    kept, own = [], {}; F = np.zeros((0, 3))
    for n, f, k in sorted(entries, key=lambda e: (-e[0], e[2])):
        d = np.abs(F[:, :2] - f[:2]).max(1) + 3 * (F[:, 2] != f[2]) if len(F) else None
        if d is not None and d.min() <= tol: own[k] = kept[int(d.argmin())]
        else: kept.append(k); own[k] = k; F = np.vstack([F, f])
    return kept, own


R = None                                # for the workers


def one_scene(job):
    """All of a scene's pictures as (kind, key) -> (cells, pixels, how often), and what stands for what."""
    key, c, kinds, tol, base_items, extra = job; w, h, s = (320, 200, 256) if c.room else FILM; out, same, feature = collections.OrderedDict(), {}, {}; steps = feature.setdefault('steps', {})
    def draw(items, back, on=None): return R.draw(items, w, h, s=s, back=back, on=on)
    behind = lambda n: draw(R.items(n), None)
    if not c.room:
        base = np.zeros((h, w), np.uint8)
        if len(c.stilllist): base = draw(c.stilllist, None)
        memo = {}; order = sorted(c.film.items(), key=lambda e: (e[1][3], e[1][4]))
        for every in (EVERY, 6, 8):
            last = None; out.clear(); before = base; changed = 0
            for a, (l, b, n, run, tick) in order:
                if last is not None and run == last[1] and 0 <= tick - last[2] < every: same["film", a] = ("film", last[0]); out["film", last[0]][2] += n; continue
                if a not in memo: memo[a] = draw(R.items(l), behind(b))
                p = memo[a]; k, t = differs(p, before); changed += len(k); before = p; out["film", a] = [k, t, n]; same["film", a] = ("film", a); last = a, run, tick
            if changed < 9000: break
        # each is kept as what differs from the one before; now and then all of it, to begin from; with the number of the one it needs
        before = base; feature["film"] = order_ = []
        for n, a in enumerate([a for _, a in out]):
            whole = n % 24 == 0; k, t = differs(memo[a], base if whole else before); k2, t2 = differs(memo[a], base)
            if len(k2) <= len(k): whole, k, t = True, k2, t2
            out["film", a][:2] = k, t; order_.append((a, whole)); before = memo[a]
        return key, base, out, same, feature, None, []
    back = behind(c.backs.most_common(1)[0][0]); items = c.items
    always = [at for at, n in c.stamps.items() if n > .9 * c.count]; still = c.stilllist if base_items is None else base_items
    whole = {}                                                   # what is always there, in the order in which it is drawn, with a mark of when the hero is
    for l in c.examples: 
        for i in live(R.items(l))[1]:
            if int(i[1]) in always and int(i[1]) not in whole: whole[int(i[1])] = i
    fixed = list(whole.values()); after = {at: c.after[at] > .5 * c.stamps[at] for at in whole}
    bare = draw(still, back); base = draw(fixed, back, bare) if fixed else bare; front = np.zeros((h, w), np.uint8) + 99
    if any(after.values()): front = draw([i for i in fixed if after[int(i[1])]], front, front)
    mask = (cells(front) != 99).mean(1) > .5
    if extra is not None: k, t = differs(draw(fixed, back, draw(extra, back)) if fixed else draw(extra, back), base); out["still", key[1]] = [k, t, c.n]
    def together(items):
        """These and what is always there, in the right order: that of the script."""
        at = {int(i[1]): n for n, i in enumerate(fixed)}; return items
    for q, states in c.layers.items():
        if not states: continue
        kindsof = collections.Counter(); 
        for l, b, n, its in states.values():
            for i in its: kindsof[(R.operands(key[0], int(i[1])))] += 0
        seen = collections.defaultdict(set)
        for l, b, n, its in states.values():
            for i in its: seen[R.operands(key[0], int(i[1]))].add((int(i[1]), int(i[3]), int(i[4])))
        lead = max(seen, key=lambda o: (len(seen[o]), str(o))); feature[q] = lead; entries = []
        for hsh, (l, b, n, its) in states.items():
            f = [i for i in its if R.operands(key[0], int(i[1])) == lead]; f = f[-1] if f else its[-1]; entries.append((n, (int(f[3]), int(f[4]), R.sites[key[0]][int(f[1])] & 255), hsh))
        t_ = 3; ready = {}
        while True:                                              # coarser steps for what is large
            kept, own = spread(entries, t_)
            for hsh in kept:
                if hsh in ready: continue
                l = R.items(states[hsh][0]); _, lv = live(l); want = [i for i in lv if int(i[1]) in whole or kinds.get((key[0], int(i[1]))) == q]; ready[hsh] = differs(draw(want, back, bare), base)
            if sum(len(ready[hsh][0]) for hsh in kept) <= MOST or t_ > 24: break
            t_ *= 1.3
        times = collections.Counter()
        for n, f, hsh in entries: times[own[hsh]] += n; same[q, hsh] = (q, own[hsh]); feature[q, hsh] = f
        for hsh in kept: out[q, hsh] = [*ready[hsh], times[hsh]]
        steps[q] = t_
    for at, n in c.stamps.items():
        if at in whole: continue
        item = c.stamp_item[at]; k, t = differs(draw([item], back, base), base)
        if after_fixed := [i for i in fixed if c.order.get((at, int(i[1])), 0) > 0]: k, t = differs(draw([item] + after_fixed, back, base), base)
        out["stamp", at] = [k, t, n]; same["stamp", at] = ("stamp", at)
    return key, base, out, same, feature, mask, sorted(whole)


def bake(R_, keys, tol={}, workers=11):
    global R
    R = R_; W = gather(R, keys)
    W.used = {(p, at) for p in range(9) for at in R.sites[p] if R.L.used_at(p, at)}     # calls that were ever made
    # scenes of one room that differ in a few pieces only share its base
    rooms = [(k, c) for k, c in W.scenes.items() if c.room]; W.parent = {}
    pic = {k: R.draw(c.stilllist, back=R.draw(R.items(c.backs.most_common(1)[0][0]))) for k, c in rooms}
    for k, c in rooms:
        best = max((q for q, _ in rooms if q[0] == k[0] and (pic[q] == pic[k]).reshape(-1).mean() > .75), key=lambda q: (W.scenes[q].count, -q[1]))
        W.parent[k] = best
    for k in W.parent:
        while W.parent[W.parent[k]] != W.parent[k]: W.parent[k] = W.parent[W.parent[k]]
    for k, c in rooms:                       # what children show belongs to the parent
        p = W.scenes[W.parent[k]]
        if p is c: continue
        for q, st in c.layers.items():
            for h, e in st.items():
                if h in p.layers[q]: p.layers[q][h][2] += e[2]
                else: p.layers[q][h] = e
        p.stamps.update(c.stamps); p.after.update(c.after); p.count += c.count; p.small.update(c.small); p.sprites.update(c.sprites); p.light += c.light; p.pals.update(c.pals); p.stamp_item = {**c.stamp_item, **p.stamp_item}; p.order.update(c.order); p.examples = p.examples + c.examples[:3]
    from multiprocessing import get_context
    jobs = []
    for k, c in W.scenes.items():
        if not c.room or W.parent[k] == k: jobs.append((k, c, W.kinds, tol, None, None))
    with get_context("fork").Pool(workers) as pool: made = pool.map(one_scene, jobs, chunksize=1)
    W.made = {m[0]: m[1:] for m in made}; W.stills = {}
    for k, c in rooms:                       # the children's own backgrounds, as pieces
        p = W.parent[k]
        if p == k: W.stills[k] = p, None; continue
        base, out, same, feature, mask, whole = W.made[p]; back = R.draw(R.items(c.backs.most_common(1)[0][0])); it = [W.scenes[p].stamp_item[a] for a in whole]
        a = R.draw(c.stilllist, back=back); a = R.draw(it, back=back, on=a) if it else a; cs, t = differs(a, base); out["still", k[1]] = [cs, t, c.n]; W.stills[k] = p, ("still", k[1])
    return W


class World: pass


def gather(R, keys):
    """All scenes with their pictures: states by the keys the engine will have."""
    runs, scenes, kinds, groups, big = scenery.survey(R, keys); W = World(); W.scenes = scenes; W.kinds = kinds; W.groups = groups
    for c in scenes.values(): c.film = collections.OrderedDict(); c.layers = collections.defaultdict(dict); c.stamps = collections.Counter(); c.after = collections.Counter(); c.small = collections.Counter(); c.sprites = collections.Counter(); c.light = 0; c.stamp_item = {}; c.examples = []; c.order = collections.Counter(); c.stilllist = None; c.count = 0; c.backs = collections.Counter()
    for n, (k, start) in enumerate(runs):
        s, _ = R.run(k, start); last = None
        for r in s:
            key = int(r["part"]), int(r["still"]); c = scenes[key]; c.pals[int(r["pal"])] += 1; l = R.items(r["list"]); st, lv = live(l); c.stilllist = st
            if not c.room:
                e = c.film.get(int(r["all"]))
                if e is None: c.film[int(r["all"])] = [int(r["list"]), int(r["back"]), 1, n, int(r["tick"])]
                else: e[2] += 1
                continue
            c.backs[int(r["back"])] += 1; hero = False; seen = set(); by = {}; order = []
            for i in lv:
                at = int(i[1])
                if at < 0: continue
                q = kinds[key[0], at]
                if q == SPRITE: hero = True; c.sprites[int(i[2])] += 1
                elif q == SMALL: c.small[int(i[2])] += 1
                elif q == LIGHT: c.light += 1
                elif q == STAMP and at not in seen: seen.add(at); c.stamps[at] += 1; c.after[at] += hero; c.stamp_item[at] = i; order.append(at)
                elif q < LAYERS: by.setdefault(q, []).append(i)
            c.count += 1
            if len(c.examples) < 40 and c.count % 7 == 1: c.examples.append(int(r["list"]))
            if c.count % 5 == 1 and len(order) < 60: c.order.update((a, b) for x, a in enumerate(order) for b in order[x + 1:])
            for q, items in by.items():
                h = int(r["layer"][q]); e = c.layers[q].get(h)
                if e is None: c.layers[q][h] = [int(r["list"]), int(r["back"]), 1, items]
                else: e[2] += 1
    return W


if __name__ == "__main__":
    import time
    from record import Recorder, keys_of
    t = time.time(); R0 = Recorder(sys.argv[1], sys.argv[2]); keys = keys_of(sys.argv[3]); W = bake(R0, keys); print("%.1f s" % (time.time() - t)); tiles = collections.Counter(); ncells = 0; per = {}
    for k, (base, out, same, feature, mask, whole) in W.made.items():
        c = W.scenes[k]; rgb = R0.palette(k[0], c.pals.most_common(1)[0][0]); n = collections.Counter(); own = set()
        for t_, w in [(cells(base), 20)] + [(t_, w) for _, t_, w in out.values()]:
            for row in np.stack([(t_ == v).sum(1) for v in range(16)], 1).astype(np.uint8): n[row.tobytes()] += w
        C = Colours(rgb, n, c.light > 20)
        for t_, w in [(cells(base), 50)] + [(t_, w) for _, t_, w in out.values()]:
            if len(t_):
                for x in C.convert(t_)[0]: tiles[x.tobytes()] += w; own.add(x.tobytes())
        ncells += sum(len(o[0]) for o in out.values()); per[k] = len(own)
        if len(own) > 1700: print(k, "room" if c.room else "film", len(out), "pictures", sum(len(o[0]) for o in out.values()), "cells", len(own), "tiles", {q: round(v) for q, v in feature["steps"].items()})
    print(len(tiles), "tiles", ncells, "cells %.1f s" % (time.time() - t)); import ctypes as Ct
    order = sorted(tiles, key=lambda b: (-tiles[b], b)); a = np.frombuffer(b"".join(order), np.uint8).copy()
    for most in (1, 2, 3, 4, 5, 6, 8):
        rep = np.zeros(len(order), np.int32); sl = np.ones(len(order), np.float32); n = R0.L.merge(a.ctypes.data_as(Ct.c_void_p), sl.ctypes.data_as(Ct.c_void_p), len(order), most, rep.ctypes.data_as(Ct.c_void_p)); print("up to", most, "dots:", n, "%.1f s" % (time.time() - t))
