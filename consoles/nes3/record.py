"""Runs the game's own scripts, and tells what every picture is made of. Recorder(ORIGINAL, WORK)."""
import ctypes as C, random, re, subprocess, sys
from pathlib import Path
import numpy as np
HERE = Path(__file__).resolve().parent; sys.path[:0] = [str(HERE.parent / "nes2"), str(HERE.parent)]
SHOWN = np.dtype([(n, "<i4") for n in ("tick", "part", "pal", "list", "back", "wait", "sounds")] + [("still", "<u2"), ("all", "<u2"), ("layer", "<u2", 16)] + [("var", "<i2", 256)])
ITEM = ("part", "at", "shape", "x", "y", "z", "col")


class Recorder:
    def __init__(self, original, work):
        import baked
        self.G = G = baked.original(original, work); self.res = res = G.resources(); so = Path(work) / "record.so"; src = HERE / "record.cpp"
        if not so.exists() or so.stat().st_mtime < src.stat().st_mtime: subprocess.run(["g++", "-O2", "-shared", "-fPIC", "-o", so, src], check=True)
        self.L = L = C.CDLL(str(so))
        for n, d in res.items():
            if n < 128: L.set_resource(n, bytes(d), len(d))
        for i, p in enumerate(G.PARTS): L.set_part(i, p[0], p[1], p[2], G.actors(res, p))
        L.init(); self.lists = {}; self.sites = []; import bake
        for i, p in enumerate(G.PARTS): self.sites.append({d[0]: n for n, d in enumerate(bake.draws(res[p[1]]))})
        self.about = [{d[0]: d for d in bake.draws(res[p[1]])} for p in G.PARTS]; self.classes = {}
        for i in range(len(G.PARTS)):
            for at in self.sites[i]: self.put(i, at, 16)
        self.find_covers()

    def put(self, part, at, kind):
        """What becomes of what is drawn at this place of a script: see record.cpp."""
        n = self.sites[part][at]; d = self.about[part][at]; v = self.vars_of(part, at); kind |= self.classes.get((part, at), 0) & 64; self.classes[part, at] = kind; self.L.set_site(part, at, n, kind, v)

    def vars_of(self, part, at):
        """1: x, 2: y, 4: size come from the game's variables."""
        c = self.res[self.G.PARTS[part][1]]
        if self.about[part][at][1]: return 0
        o = c[at - 1]; return (1 if not o & 0x20 and o & 0x10 else 0) | (2 if not o & 8 and o & 4 else 0) | (4 if o & 3 == 1 else 0)

    def operands(self, part, at):
        """Where x, y and the size come from: the number of a variable, or None."""
        c = self.res[self.G.PARTS[part][1]]
        if self.about[part][at][1]: return None, None, None
        o = c[at - 1]; p = at + 2; x = c[p] if not o & 0x20 and o & 0x10 else None; p += 1 if o & 0x30 else 2; y = c[p] if not o & 8 and o & 4 else None; p += 1 if o & 12 else 2; return x, y, c[p] if o & 3 == 1 else None

    def find_covers(self):
        for i, p in enumerate(self.G.PARTS):
            for at, (_, _, own, shape, place, size, _) in self.about[i].items():
                if place is None or size is None: continue
                a = self.draw([(i, at, (self.G.actors(self.res, p) if own else p[2]) << 16 | shape, *place, size, 255)], on=np.full((200, 320), 77, np.uint8), back=np.full((200, 320), 77, np.uint8))
                if (a[:199, :159] >= 16).mean() < .012: self.classes[i, at] = 64 | 16; self.put(i, at, 16)

    def run(self, keys, start=0):
        k = np.asarray(keys, np.uint8); n = self.L.record(k.tobytes(), len(k), start); assert n >= 0, n
        out = np.zeros(n, SHOWN); self.L.shown_get(out.ctypes.data_as(C.c_void_p)); m = self.L.sounds_count(); s = np.zeros((m, 4), np.int32); self.L.sounds_get(s.ctypes.data_as(C.c_void_p)); return out, s

    def items(self, n):
        if n not in self.lists: a = np.zeros((self.L.list_size(int(n)), 7), np.int32); self.L.list_get(int(n), a.ctypes.data_as(C.c_void_p)); self.lists[n] = a
        return self.lists[n]

    def draw(self, items, w=320, h=200, ox=0, oy=0, s=256, back=None, on=None):
        out = np.zeros((h, w), np.uint8) if on is None else on.copy(); a = np.ascontiguousarray(items, np.int32)
        self.L.draw(a.ctypes.data_as(C.c_void_p), len(a), w, h, ox, oy, s, back.ctypes.data_as(C.c_void_p) if back is not None else None, out.ctypes.data_as(C.c_void_p)); return out

    def palette(self, part, n):
        import colours; d = self.res[self.G.PARTS[part][0]]; return colours.rgb16(bytes(d[32 * n:32 * n + 32]))


def keys_of(file): return [int(k) for n, k in re.findall(r"\{(\d+),(\d+)\}", Path(file).read_text()) for _ in range(int(n))]


def wandering(keys, start, seed, length=1500):
    """The recorded run up to a tick, then keys at random."""
    r = random.Random(seed); out = list(keys[:start])
    while len(out) < start + length: out += [(0, 1, 1, 1, 2, 2, 2, 17, 18, 16, 9, 10, 5, 6, 8, 4)[r.randrange(16)]] * (5 << r.randrange(4))
    return out[:start + length]


if __name__ == "__main__":
    import time
    from PIL import Image
    R = Recorder(sys.argv[1], sys.argv[2]); keys = keys_of(sys.argv[3]); t = time.time(); s, snd = R.run(keys); print(len(keys), "ticks", len(s), "pictures", R.L.list_count(), "lists", len(snd), "sounds %.1f s" % (time.time() - t))
    for p in range(9):
        q = s[s["part"] == p]
        if len(q): print("part", p, "ticks", q["tick"][0], q["tick"][-1], "pictures", len(q), "different", len(set(zip(q["list"], q["pal"]))), "backs", len(set(q["back"])), "waits", dict(zip(*map(list, np.unique(q["wait"], return_counts=True)))))
    pick = np.linspace(0, len(s) - 1, 40).astype(int); sheet = Image.new("RGB", (8 * 324, 5 * 204))
    for i, n in enumerate(pick):
        b = R.draw(R.items(s["back"][n])); a = R.draw(R.items(s["list"][n]), back=b); sheet.paste(Image.fromarray(np.asarray(R.palette(s["part"][n], s["pal"][n])).astype(np.uint8)[a]), (i % 8 * 324, i // 8 * 204))
    sheet.save(Path(sys.argv[2]) / "sheet.png")
