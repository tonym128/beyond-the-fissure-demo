"""NES v3: finds out what the whole game shows. survey(R, KEYS) gives every scene (a room, or a shot of a film), what stands still in it, what moves,
and each picture of what moves that was ever seen; in the recorded run and in runs that leave it.

A room is shown at its own size and scrolls (40x25 tiles); a film is made smaller, so that all of it fits (32x20). In a room the hero and small things
are sprites; other things that move are layers of tiles, all pieces placed by the same variables being one; pieces with one fixed place are stamps."""
import collections
import numpy as np
from record import wandering
SPRITE, SMALL, LIGHT, NOTHING, STAMP = 17, 18, 19, 20, 21; LAYERS = 16
FILM = (256, 160, 205)
STARTS = range(2300, 18300, 100); LONG = 700


class Scene:
    def __init__(self, part, still): self.part, self.still = part, still; self.pictures = collections.Counter(); self.hero = 0; self.n = 0; self.pals = collections.Counter(); self.first = None; self.room = False


def live(l):
    m = np.flatnonzero(l[:, 1] == -4); k = m[-1] + 1 if len(m) else 0; return l[:k], l[k:]


def cells(p): h, w = p.shape; return p.reshape(h // 8, 8, w // 8, 8).transpose(0, 2, 1, 3).reshape(-1, 64)


def boxes(R):
    known = {}
    def box(i):
        k = int(i[2]), min(int(i[5]), 512) if i[5] != 64 else 64
        if k not in known:
            a = R.draw([(*i[:3], 300, 300, k[1], 255)], 640, 640, on=np.full((640, 640), 77, np.uint8), back=np.full((640, 640), 88, np.uint8)) != 77; ys, xs = np.flatnonzero(a.any(1)), np.flatnonzero(a.any(0))
            known[k] = (int(xs[-1] - xs[0] + 1), int(ys[-1] - ys[0] + 1)) if len(xs) else (0, 0)
        return known[k]
    return box


def lights(R, shape):
    """Does it lighten what is there?"""
    a = R.draw([(0, 0, shape, 160, 100, 64, 255)], on=np.zeros((200, 320), np.uint8), back=np.zeros((200, 320), np.uint8)); return (a == 8).sum() > 0 and set(np.unique(a)) <= {0, 8}


def runs_of(keys): return [(keys, 0)] + [(wandering(keys, t, t, LONG), t) for t in STARTS]


def survey(R, keys):
    runs = runs_of(keys); box = boxes(R); scenes = collections.OrderedDict(); biggest = collections.defaultdict(lambda: [0, 0]); shape_at = {}
    def look(first):
        for n, (k, start) in enumerate(runs):
            s, snd = R.run(k, start)
            for r in s: yield n, r
    # once to find the rooms and what each place in the scripts draws
    for n, r in look(True):
        key = int(r["part"]), int(r["still"]); c = scenes.get(key)
        if c is None: c = scenes[key] = Scene(*key); c.first = r["tick"] + 100000 * n; c.items = R.items(r["list"])
        l = R.items(r["list"]); _, lv = live(l); c.n += 1; h = (lv[:, 3] == r["var"][0]) & (lv[:, 4] == r["var"][1]) & (lv[:, 5] == 64); c.hero += h.any()
        for i in lv:
            if i[1] >= 0: b = box(i); q = biggest[int(i[0]), int(i[1])]; q[0] = max(q[0], b[0]); q[1] = max(q[1], b[1]); shape_at[int(i[0]), int(i[1])] = int(i[2])
    for c in scenes.values(): c.room = 2 <= c.part <= 7 and (c.hero * 2 > c.n or c.hero > 60)
    # what belongs together in the rooms, and what overlaps so often that it has to be drawn as one
    inside = {k for k, c in scenes.items() if c.room}; count = collections.Counter(); sizes = collections.defaultdict(lambda: [0, 0]); kinds = {}; over = collections.Counter(); both = collections.Counter()
    def group(part, at, w, h):
        o = R.operands(part, at)
        if lights_[part, at] and o == (0x4C, 0x4D, 0x2B): return LIGHT
        if o[0] == 0 and o[1] == 1 and o[2] is None: return SPRITE
        if o[0] == 0 and o[1] in (0x0C, 6): return NOTHING     # his shadow
        if o == (None, None, None): return STAMP
        if w * h <= 260 and w <= 24 and h <= 24 and o[2] is None: return SMALL
        return o
    lights_ = {k: lights(R, sh) for k, sh in shape_at.items()}; g = {k: group(*k, *b) for k, b in biggest.items()}
    for n, r in look(False):
        if (int(r["part"]), int(r["still"])) not in inside: continue
        p = int(r["part"]); there = {}
        for i in live(R.items(r["list"]))[1]:
            if i[1] < 0: continue
            o = g[p, int(i[1])]
            if isinstance(o, tuple):
                w, h = box(i); b = there.get(o); q = (i[3] - w // 2, i[4] - h // 2, i[3] + w // 2, i[4] + h // 2); there[o] = q if b is None else (min(b[0], q[0]), min(b[1], q[1]), max(b[2], q[2]), max(b[3], q[3])); count[p, o] += 1
        t = list(there)
        for a in range(len(t)):
            for b in range(a):
                k = (p, *sorted((t[a], t[b]), key=str)); both[k] += 1; u, v = there[t[a]], there[t[b]]; over[k] += u[0] < v[2] and v[0] < u[2] and u[1] < v[3] and v[1] < u[3]
    of = {}
    def root(k):
        while of.get(k, k) != k: k = of[k]
        return k
    spark = (0x59, 0x5A, 0x6C)
    for (p, a, b), n in over.items():
        if spark not in (a, b) and n > .3 * both[p, a, b] and n > 20: of[root((p, a))] = root((p, b))
    number = {}; groups = {}
    for (p, o), n in count.most_common():
        k = root((p, o)); number.setdefault(p, {}).setdefault(k, len(number.get(p, {}))); groups.setdefault(p, {}).setdefault(number[p][k], []).append(o)
    for (p, at), o in g.items(): kinds[p, at] = o if not isinstance(o, tuple) else number[p][root((p, o))] if (p, o) in count else NOTHING
    for (p, at), k in kinds.items(): assert k < LAYERS or k > 16; R.put(p, at, k)
    return runs, scenes, kinds, groups, biggest


if __name__ == "__main__":
    import sys
    from record import Recorder, keys_of
    R = Recorder(sys.argv[1], sys.argv[2]); keys = keys_of(sys.argv[3]); runs, scenes, kinds, groups, big = survey(R, keys)
    print(len(scenes), "scenes", sum(c.room for c in scenes.values()), "rooms"); print({p: {n: ['.'.join('%02X' % v if v is not None else '--' for v in o) for o in l] for n, l in g.items()} for p, g in groups.items()})
