"""NES v3: lays the whole game out for the cartridge. lay.py ORIGINAL WORK KEYS SYMBOLS|- [replay]: writes chr.bin, banks.bin, data.inc.

Tiles: 1 MB, in four quarters of 16384; a scene's background is in one of them, sprites are pieces of 1 KB from anywhere.
A picture is what differs from its scene's background (that is a picture too, of all cells). It is a row of commands for a pen that goes from left
to right; cells are counted row by row, 40 to each. A command has three bits, then five: how many cells, less one.
0: all their tiles, all that goes with them (bank | colours << 6); 1: a tile for all, what goes with it; 2: the first tile (each has the one after the
last one's), what goes with them; 3: their tiles, what goes with all; 4: their tiles, their colours (two bits each), in the bank of the last 6;
5: the first tile, their colours; 6: a bank, or the end if the five bits are 1; 7: so many cells further, or if that is 0: to a row and column.
A scene: see scene_record()."""
import collections, ctypes, inspect, pickle, re, struct, sys, hashlib
from pathlib import Path
import numpy as np
HERE = Path(__file__).resolve().parent; sys.path[:0] = [str(HERE), str(HERE.parent / "nes2"), str(HERE.parent)]
import record, pictures, colours, scenery, audio3, camera
sys.path.insert(0, str(HERE)); import script
from cartridge import Cartridge, BANK
from scenery import LAYERS, LIGHT, NOTHING, SMALL, SPRITE, STAMP, cells
ROM_BANKS = 126; BITS = pictures.BITS
HERO = [0x0F, 0x0F, 0x06, 0x0F, 0x37, 0x27, 0x37, 0x37, 0x0F, 0x17, 0x16, 0x18, 0x27, 0x37, 0x37, 0x37]
SUIT = [(0x0F, 0x16, 0x37), (0x06, 0x16, 0x37), (0x0F, 0x06, 0x16)]; STANDS = {0x0F: (0, 1), 0x06: (2,), 0x16: (10,), 0x37: (13,)}


def prepared(R, keys, work):
    code = b"".join((HERE / f).read_bytes() for f in ("record.cpp", "record.py", "scenery.py", "pictures.py")) + bytes(keys); mark = hashlib.sha256(code).hexdigest(); keep = work / "world.pickle"
    if keep.exists():
        d = pickle.loads(keep.read_bytes())
        if d[0] == mark:
            for (p, at), k in d[1].kinds.items(): R.put(p, at, k)
            return d[1]
    W = pictures.bake(R, keys)
    for c in W.scenes.values(): c.items = None
    keep.write_bytes(pickle.dumps((mark, W))); return W


class Sprites:
    """Pieces of 8x16, 32 to a page of 1 KB; a sprite is a list of (down, piece, mirrored << 6 | colours, right) in one page."""
    def __init__(self): self.pages, self.known = [], {}
    def put(self, pieces):
        """pieces: [(dx, dy, 32 bytes, set)] -> (page, record)"""
        flip = lambda b: bytes(int(f"{v:08b}"[::-1], 2) for v in b); want = {min(p[2], flip(p[2])) for p in pieces}; assert len(want) <= 32; best = None
        for n, g in enumerate(self.pages):
            new = len(want - g.keys())
            if len(g) + new <= 32 and (best is None or new < best[0]): best = new, n
        if best is None: self.pages.append({}); best = 0, len(self.pages) - 1
        g = self.pages[best[1]]; rec = bytearray([len(pieces)])
        for dx, dy, b, q in pieces:
            k = min(b, flip(b)); g.setdefault(k, len(g)); rec += struct.pack("bBBb", dy, g[k] * 2, q | (64 if k != b else 0), dx)
        return best[1], bytes(rec)


def cut(p, sets, D, mark=99, most=30):
    """A drawing (canvas 640 wide, its place at 320, 320) as 8x16 pieces with the sets of three colours that suit them best."""
    ys, xs = np.flatnonzero((p != mark).any(1)), np.flatnonzero((p != mark).any(0))
    if not len(ys): return []
    best = None
    for oy in range(16):
        for ox in range(8):
            y0, x0 = ys[0] - oy, xs[0] - ox; h, w = -(-(ys[-1] + 1 - y0) // 16) * 16, -(-(xs[-1] + 1 - x0) // 8) * 8
            f = (p[y0:y0 + h, x0:x0 + w] != mark).reshape(h // 16, 16, w // 8, 8).any((1, 3)); k = (f.sum(), f.sum(1).max())
            if best is None or k < best[0]: best = k, y0, x0, f
    _, y0, x0, f = best; out = []; spots = [(int(a), int(b)) for a, b in np.argwhere(f)]
    if len(spots) > most: spots = sorted(sorted(spots, key=lambda s: -(p[y0 + s[0] * 16:][:16, x0 + s[1] * 8:][:, :8] != mark).sum())[:most])
    for r, c in spots:
        t = p[y0 + r * 16:y0 + r * 16 + 16, x0 + c * 8:x0 + c * 8 + 8]; m = t != mark; n = np.bincount(t[m], minlength=16); e = [(n * D[s].min(0)).sum() for s in sets]; q = int(np.argmin(e)); v = np.where(m, D[sets[q]].argmin(0)[np.minimum(t, 15)] + 1, 0); b = b""
        for h in (0, 8): b += bytes(int((v[h + y] & 1) @ BITS) for y in range(8)) + bytes(int((v[h + y] >> 1) @ BITS) for y in range(8))
        out.append((x0 + c * 8 - 320, y0 + r * 16 - 320, b, q))
    return out


def runs(k, n, x, width):
    """A picture's cells as bytes. n: tile numbers in the quarter; x: bank and colours. The shortest way to say it, more or less."""
    out = bytearray(); m = len(k); a = 0; n = [v & 255 for v in n]; k = [v // width * 40 + v % width for v in k]; at = 0; bank = None
    while a < m:
        e = a + 1
        while e < m and k[e] == k[e - 1] + 1 and k[e] // 40 == k[a] // 40: e += 1
        gap = k[a] - at
        if gap: out += bytes([7 << 5 | gap]) if gap < 32 else bytes([7 << 5, *divmod(k[a], 40)])
        best = [(0, 0, 0, bank)] + [(1 << 30, 0, 0, None)] * (e - a)   # (bytes, from where, how, the bank then)
        for i in range(a, e):
            c, _, _, was = best[i - a]; one = same = alike = follow = True; b = x[i] & 63; more = 2 * (b != was)
            for j in range(i + 1, min(e, i + 32) + 1):
                l = j - i; q = (l + 3) // 4
                if l > 1: one = one and x[j - 1] == x[i]; same = same and x[j - 1] & 63 == b; alike = alike and n[j - 1] == n[i]; follow = follow and n[j - 1] == n[i] + l - 1
                ways = [(1 + 2 * l, 0, was)]
                if one: ways.append((2 + l, 3, was))
                if one and alike: ways.append((3, 1, was))
                if one and follow: ways.append((3, 2, was))
                if same: ways.append((more + 1 + l + q, 4, b))
                if same and follow: ways.append((more + 2 + q, 5, b))
                for cost, how, bk in ways:
                    if c + cost < best[j - a][0]: best[j - a] = c + cost, i, how, bk
        j = e; way = []
        while j > a: _, i, how, bk = best[j - a]; way.append((i, j, how, bk)); j = i
        for i, j, how, bk in reversed(way):
            if how > 3 and bk != bank: out += bytes([6 << 5, bk])
            bank = bk; sets = bytes(sum((x[v] >> 6) << 2 * (v - g) for v in range(g, min(g + 4, j))) for g in range(i, j, 4)); t = bytes(n[i:j])
            out += bytes([how << 5 | j - i - 1]) + {0: t + bytes(x[i:j]), 1: bytes([n[i], x[i]]), 2: bytes([n[i], x[i]]), 3: t + bytes([x[i]]), 4: t + sets, 5: t[:1] + sets}[how]
        at = k[e - 1] + 1; a = e
    return bytes(out) + b"\xC1"


def main():
    work = Path(sys.argv[2]); R = record.Recorder(sys.argv[1], work); keys = record.keys_of(sys.argv[3]); names = None
    if sys.argv[4] != "-": names = {m[2]: int(m[1], 16) for m in re.finditer(r"^al ([0-9A-F]+) \.(\w+)", Path(sys.argv[4]).read_text(), re.M)}
    W = prepared(R, keys, work); ahead, _ = camera.choose(R, keys, {k for k, c in W.scenes.items() if c.room}, W.parent); starts = start_pictures(R, W, keys); G = R.G; w16 = lambda v: struct.pack("<H", v & 0xFFFF); inc = []
    line = lambda name, v: inc.append(f"{name}: .byte " + ",".join(str(int(x)) for x in v))
    # --- tiles, by scene; a scene's sets of colours are its own
    keep = work / "tiles.pickle"; mark = hashlib.sha256((work / "world.pickle").read_bytes()[:200] + (HERE / "pictures.py").read_bytes() + (inspect.getsource(scene_tiles) + inspect.getsource(start_pictures) + str(LETTERS)).encode() + bytes([NEAR])).hexdigest(); conv = {}
    d = pickle.loads(keep.read_bytes()) if keep.exists() else (None, None)
    if d[0] == mark: conv = d[1]
    else:
        from multiprocessing import get_context
        global _W, _R
        _W, _R = W, R
        with get_context("fork").Pool(11) as pool: conv = dict(pool.map(scene_tiles, list(W.made), chunksize=1))
        keep.write_bytes(pickle.dumps((mark, conv)))
    sprites = Sprites(); L = np.array(colours.LAB); suit_sets = [list(s) for s in SUIT]; sprite_of = {}; D = np.sqrt(((L[:, None] - L[HERO][None]) ** 2).sum(2)); recs = []
    def sprite(shape, zoom, sets, D, key):
        if key not in sprite_of:
            p = R.draw([(0, 0, shape, 320, 320, zoom, 255)], 640, 640, on=np.full((640, 640), 99, np.uint8), back=np.full((640, 640), 99, np.uint8)); recs.append(sprites.put([(x, y, b, q + (3 if len(sets) == 1 else 0)) for x, y, b, q in cut(p, sets, D)])); sprite_of[key] = len(recs)
        return sprite_of[key]
    own = {}; small_colours = {}
    for k, (base, out, same, feature, mask, whole) in W.made.items():
        c = W.scenes[k]
        if not c.room: continue
        for sh, n in sorted(c.sprites.items()): sprite(sh, 64, suit_sets, D, sh)
        look = conv[k][0].look; count = collections.Counter()
        for sh, n in c.small.items():
            p = R.draw([(0, 0, sh, 320, 320, 64, 255)], 640, 640, on=np.full((640, 640), 99, np.uint8), back=np.full((640, 640), 99, np.uint8))
            for v, m in zip(*np.unique(p[p != 99], return_counts=True)): count[look[v]] += int(m) * n
        three = [a for a, _ in count.most_common(3)]; three += [0x20] * (3 - len(three)); small_colours[k] = three, {a: [i for i in range(16) if look[i] == a] or [15] for a in three}; D2 = np.sqrt(((L[:, None] - L[look][None]) ** 2).sum(2))
        for sh in sorted(c.small): own[k, sh] = sprite(sh, 64, [three], D2, (sh, *three))
    print(len(recs), "sprites in", len(sprites.pages), "pages")
    # --- into the quarters: scenes that have tiles in common should be together; the parts in their order do that well
    room = [16384 - 64 * n for n in (0, 0, 0, 0)]; pages = len(sprites.pages); room[3] -= 64 * pages; assert pages < 256
    order = list(W.made); size = {k: conv[k][3] for k in order}; total = sum(size.values()); quarter = {}; q = 0; got = 0; share = [r / sum(room) for r in room]
    for k in order:
        if q < 3 and got + size[k] / 2 > share[q] * total: q += 1; got = 0
        quarter[k] = q; got += size[k]
    number = {}; chr_ = bytearray(1 << 20); used = []
    for q in range(4):
        weight = collections.Counter(); slack = {}
        for k in order:
            if quarter[k] != q: continue
            for (t, s, n) in conv[k][1].values():
                for b in map(bytes, t): weight[b] += n
        weight[bytes(16)] += 1 << 40; o = sorted(weight, key=lambda b: (-weight[b], b)); a = np.frombuffer(b"".join(o), np.uint8).copy(); rep = np.zeros(len(o), np.int32); sl = np.array([1.0 if weight[b] > 30 else 1.4 for b in o], np.float32)
        for most in range(0, 20):
            n = R.L.merge(a.ctypes.data_as(ctypes.c_void_p), sl.ctypes.data_as(ctypes.c_void_p), len(o), most, rep.ctypes.data_as(ctypes.c_void_p))
            if n <= room[q]: break
        first = {}; which = {b: int(rep[i]) for i, b in enumerate(o)}     # numbered in the order in which pictures name them: neighbours follow each other; 0 is empty
        first[which[bytes(16)]] = 0
        for k in order:
            if quarter[k] != q: continue
            for name, (t, _, _) in conv[k][1].items():
                for b in map(bytes, t): first.setdefault(which[b], len(first))
        for i, v in first.items(): at = (q << 18) + 16 * v; chr_[at:at + 16] = o[i]
        number[q] = {b: first[int(rep[i])] for i, b in enumerate(o)}; used.append((len(o), n, most))
    for i, g in enumerate(sprites.pages):
        at = (1 << 20) - 1024 * (pages - i)
        for b, n in g.items(): chr_[at + 32 * n:at + 32 * n + 32] = b
    page0 = 1024 - pages; print("quarters (tiles, kept, dots):", used)
    cart = Cartridge(ROM_BANKS); pics = [b"\xC1"]; pic_of = {b"\xC1": 0}
    def values(k, name): num = number[quarter[k]]; t, s, _ = conv[k][1][name]; n = np.array([num[bytes(b)] for b in t], int); return n, n >> 8 | np.asarray(s, int) << 6
    ground = {k: values(k, "base") for k in W.made}
    def add(b):
        if b not in pic_of: pic_of[b] = len(pics); pics.append(b)
        return pic_of[b]
    def picture(k, name, on=None):
        """on: the tiles that are there, and what goes with them. Cells that came out the same as those are left out; so are near misses that the merging of tiles made equal."""
        cs = np.asarray(conv[k][2][name], int); n, x = values(k, name); there = on or ground[k]; new = (n != there[0][cs]) | (x != there[1][cs]); cs, n, x = cs[new], n[new], x[new]
        if on: on[0][cs] = n; on[1][cs] = x
        b = runs(cs.tolist(), n.tolist(), x.tolist(), 40 if W.scenes[k].room else 32); ncells[0] += len(cs)
        return add(b)
    def film(k, seq):
        out = []; on = None
        for a, whole in seq:
            if whole: on = [v.copy() for v in ground[k]]
            out.append(picture(k, ("film", a), on) | (0x8000 if whole else 0))
        return out
    ncells = [0]
    # --- scenes
    parts = collections.defaultdict(list); sites = R.sites
    line("light_wide", light_table(R, W)); records = []; index = {}; pal_no = {}
    for k, (base, out, same, feature, mask, whole) in W.made.items():
        c = W.scenes[k]; C = conv[k][0]; num = number[quarter[k]]; n, x = ground[k]; b_base = add(runs(list(range(len(n))), n.tolist(), x.tolist(), 40 if c.room else 32)); own_pals = sorted(c.pals); lum = {i: R.palette(k[0], i).astype(int) for i in range(32)}; nearest = [i if i in c.pals else min(own_pals, key=lambda j: np.abs(lum[i] - lum[j]).sum()) for i in range(32)]; pb = R.palette(k[0], c.pals.most_common(1)[0][0]); pal = b""
        for i in range(32):
            rgb = R.palette(k[0], i); sp = []; same_ = np.abs(rgb.astype(int) - pb.astype(int)).max() < 4; La = colours.lab(rgb)
            def near(cs): m = La[list(cs)].mean(0); d = np.sqrt(((m - L[colours.USE]) ** 2).sum(1)); return 0x0F if m[0] < .17 else colours.USE[int(d.argmin())]
            v = {a: near(g) for a, g in STANDS.items()}
            if .2 < np.abs(rgb[10].astype(int) - (0xd0, 0x20, 0x40)).max() < 40: v = {a: a for a in STANDS}
            sp = [v[a] for st in SUIT for a in st] + ([near(small_colours[k][1][a]) if not same_ else a for a in small_colours[k][0]] if c.room else [15] * 3); pal += bytes(C.values(rgb, pb)) + bytes(sp)
        b_pal = cart.put(b''.join(w16(pal_no.setdefault(pal[24 * nearest[i]:][:24], len(pal_no))) for i in range(32))); rec = bytes([1 if c.room else 0, quarter[k], b_base & 255, b_base >> 8, ahead.get(k, 0), *split3(b_pal)])
        if c.room:
            tab = {}                             # by the number of the place: a picture or a sprite
            for (p, at), kd in W.kinds.items():
                if p != k[0]: continue
                v = 0
                if kd == STAMP and ("stamp", at) in out: v = picture(k, ("stamp", at))
                elif kd == SMALL: v = own.get((k, shape_of(R, p, at)), 0)
                elif kd == SPRITE: v = sprite_of.get(shape_of(R, p, at), 0)
                if v: tab[sites[p][at]] = v
            top = max(tab, default=0) // 16 + 1; d_ = -(-top // 32); direct = bytearray(32 * d_); blocks = b""
            for g in range(top):
                if any(16 * g + i in tab for i in range(16)): direct[g] = d_ + len(blocks) // 32; blocks += b"".join(w16(tab.get(16 * g + i, 0)) for i in range(16))
            assert len(blocks) // 32 + d_ < 256; rec += bytes(split3(cart.put(bytes(direct) + blocks)))
            m = np.zeros(1000, bool) if mask is None else mask; rec += bytes(split3(cart.put(np.packbits(m, bitorder='little').tobytes()) if m.any() else (0, 0)))
            qs = sorted(q for q in feature if isinstance(q, int)); rec += bytes([1 if c.light > 20 else 0, len(qs)])
            for q in qs:
                ent = sorted((h, own_) for (q2, h), (_, own_) in ((a, b) for a, b in same.items() if a[0] == q)); kept = sorted({o for _, o in ent}); f = lambda h: feature[q, h]
                e = b"".join(w16(h) + w16(picture(k, (q, o))) for h, o in ent); g = b"".join(bytes([min(max(f(o)[0] + 128, 0), 511) >> 1, min(max(f(o)[1] + 28, 0), 255), f(o)[2]]) + w16(picture(k, (q, o))) for o in kept)
                assert len(ent) < 2048 and len(g) < 8000, (k, q, len(ent)); kept_ = kept; rec += bytes([q]) + w16(len(ent)) + bytes(split3(cart.put(e))) + bytes([min(len(kept), 255)]) + bytes(split3(cart.put(g[:255 * 5])))
        else:
            seq = feature["film"]; at = {a: i for i, (a, _) in enumerate(seq)}; ent = sorted((h, at[own_]) for (_, h), (_, own_) in same.items()); e = b"".join(w16(h) + w16(i) for h, i in ent)
            s_ = b"".join(w16(v) for v in film(k, seq)); rec += w16(len(ent)) + bytes(split3(cart.put(e))) + w16(len(seq)) + bytes(split3(cart.put(s_)))
        index[k] = split3(cart.put(rec)), k
    byhash = collections.defaultdict(list)                       # for each part: the hash of what stands still, the scene, a piece to go on it
    for k in W.made:
        if not W.scenes[k].room and k not in starts: byhash[k[0]].append((k[1], index[k][0], 0))
    for k, (parent, name) in W.stills.items(): byhash[k[0]].append((k[1], index[parent][0], picture(parent, name) if name else 0))
    heads = []
    for p in range(9): l = sorted(byhash[p]); heads.append(cart.put(bytes([len(l)]) + b"".join(w16(h) + bytes(r) + w16(x) for h, r, x in l)))
    for n, f in (("bank", lambda a: a[0]), ("lo", lambda a: a[1]), ("hi", lambda a: a[2])): line("start_" + n, [f(index[k][0]) for k in starts])
    line("part_scenes_bank", [h[0] for h in heads]); line("part_scenes_lo", [h[1] & 255 for h in heads]); line("part_scenes_hi", [h[1] >> 8 for h in heads])
    assert len(pics) < 8192; table = b""; print(len(pics), "pictures,", ncells[0], "cells,", sum(map(len, pics)) // 1024, "KB")
    print('so far', cart.used()//1024, 'KB; backgrounds as pictures;', len(W.made), 'scenes,', sum(c.room for c in W.scenes.values()), 'rooms'); cart.most = 400
    for b in pics: a = cart.put(b); table += bytes([a[0], a[1] & 255, a[1] >> 8, eighths(b)])
    first = len(cart.banks)
    for i in range(0, len(table), BANK): cart.banks.append(bytearray(table[i:i + BANK]))
    inc.append(f"PICTURES = {first | 128}"); st = b""
    for pg, r in recs: a = cart.put(r); st += bytes([a[0], a[1] & 255, a[1] >> 8, 0, (page0 + pg) & 255, (page0 + pg) >> 8, 0, 0])
    st = bytes(8) + st; assert len(st) <= BANK; a = cart.put(st.ljust(8192, b"\0")) if len(st) > 8000 else cart.put(st); inc.append(f"SPRITES_BANK = {a[0]}\nSPRITES_AT = {a[1]}")
    b = b''.join(pal_no); assert len(pal_no) <= 341; print(len(pal_no), 'sets of colours'); first = len(cart.banks)
    for i in range(0, len(b), 341 * 24): cart.banks.append(bytearray(b[i:i + 341 * 24]))
    inc.append(f'COLOURS = {first | 128}'); cart.open.clear()
    # --- sound
    data, fxs, sn, songs, fx, ins, ikinds = audio3.bank(0x8000); assert len(data) <= BANK; cart.banks.append(bytearray(data)); inc.append(f"SOUND_BANK = {len(cart.banks) - 1 | 128}"); cart.open.clear()
    ends = [a - 0x8000 for a in fx[1:]] + [len(fxs)]; at_ = [cart.put(fxs[a - 0x8000:e]) for a, e in zip(fx, ends)]; line("fx_bank_table", [a[0] for a in at_]); line("fx_lo_table", [a[1] & 255 for a in at_]); line("fx_hi_table", [a[1] >> 8 for a in at_])
    for n, l in (("song", songs), ("ins", ins)): line(n + "_lo", [a & 255 for a in l]); line(n + "_hi", [a >> 8 for a in l])
    inc.append(f"START_SONG = {sn['M_TITLE']}\nLAST_STAGE = {last_stage(R.run(keys, 1)[0])}")
    line("ins_kind", ikinds); nt = [audio3.period(audio3.hertz(i)) for i in range(96)]; line("note_lo", [p & 255 for p in nt]); line("note_hi", [p >> 8 for p in nt])
    codes = [R.res[p[1]] for p in G.PARTS]; heard = sorted(set().union(*(G.sounds(c) for c in codes))); snum = {(r, n): i for i, (r, n) in enumerate(heard)}; line("sound_is", [audio3.which(r, n, sn) for r, n in heard] + [255])
    r = np.zeros(256, np.int32); R.L.crc_get(r.ctypes.data_as(ctypes.c_void_p)); line("crc_lo", r & 255); line("crc_hi", r >> 8)
    replay = (0, 0)
    if "replay" in sys.argv:
        rr = [(int(a), int(b)) for a, b in re.findall(r"\{(\d+),(\d+)\}", Path(sys.argv[3]).read_text())] + [(0, 0)]; replay = cart.put(struct.pack(f"<{2 * len(rr)}H", *(v for q in rr for v in q)))
    inc.append(f"REPLAY_BANK = {replay[0]}\nREPLAY_AT = {replay[1]}")
    # --- the scripts, as programs
    where = [(0, 0)] * len(G.PARTS); first_script = len(cart.banks)
    if names:
        cart.open.clear(); middle = prompts(R, W)
        for i, code in enumerate(codes):
            if codes[i] in codes[i + 1:]: continue              # the first part is the second one's again: never used itself
            leads = lead_sites(R, W, i)
            def shape(at):
                if isinstance(at, tuple): return snum.get(at[1:], len(heard))
                if (i, at) not in W.used: return "none", 0, b""     # never made in any run
                kd = W.kinds.get((i, at), NOTHING)
                v = R.vars_of(i, at); d = R.about[i][at]; how = "zoom" if v & 4 else "put" if d[4] is not None and not v & 3 and at not in leads and kd not in (SMALL, SPRITE, LIGHT) else "move"
                return how, kd | (R.classes.get((i, at), 0) & 64) | (32 if at in leads else 0) | (128 if (i, at) in middle else 0), w16(sites[i][at])
            where[i] = script.translate(code, names, shape)(cart)
    if names: where = [w if w[0] else where[len(codes) - 1 - codes[::-1].index(codes[i])] for i, w in enumerate(where)]      # the same script again
    line("part_bank", [w[0] for w in where]); line("part_lo", [w[1] & 255 for w in where]); line("part_hi", [w[1] >> 8 for w in where])
    (work / "data.inc").write_text("; written by consoles/nes3/lay.py\n" + "\n".join(inc) + "\n"); (work / "chr.bin").write_bytes(bytes(chr_))
    (work / "banks.bin").write_bytes(b"".join(bytes(b).ljust(BANK, b"\xFF") for b in cart.banks).ljust(ROM_BANKS * BANK, b"\xFF")); print("scripts", sum(len(b) for b in cart.banks[first_script:]) // 1024, "KB;", len(cart.banks), "banks of", ROM_BANKS, cart.used() // 1024, "KB")


def eighths(b):
    """Which eighths of the picture its cells are in: four bands of 7 rows, left and right."""
    r = c = i = out = 0
    while True:
        how, n = b[i] >> 5, b[i] & 31; i += 1
        if how == 7:
            if n: c += n; r += c // 40; c %= 40
            else: r, c = b[i], b[i + 1]; i += 2
        elif how == 6:
            if n: return out
            i += 1
        else:
            n += 1; q = (n + 3) // 4; i += (2 * n, 2, 2, n + 1, n + q, 1 + q)[how]; out |= (1 << r // 7 * 2) * ((c < 20) + 2 * (c + n > 20)); c += n; r += c // 40; c %= 40


def prompts(R, W):
    """The places that write what to press after a death: it is centred on the whole picture, so the camera must be in the middle."""
    known = {}; out = set()
    for p, at in W.used:
        if p == 0 or (p, at) not in W.kinds: continue
        sh = shape_of(R, p, at)
        if sh not in known:
            q = R.draw([(0, 0, sh, 320, 320, 64, 255)], 640, 640, on=np.full((640, 640), 99, np.uint8), back=np.full((640, 640), 99, np.uint8)) != 99; ys, xs = np.flatnonzero(q.any(1)), np.flatnonzero(q.any(0))
            known[sh] = len(ys) and 180 < np.ptp(xs) < 260 and 40 < np.ptp(ys) < 70 and abs(xs[0] + xs[-1] - 640) < 12 and abs(ys[0] + ys[-1] - 640) < 16 and .3 < q[ys[0]:ys[-1], xs[0]:xs[-1]].mean() < .9
        if known[sh]: out.add((p, at))
    print("prompts:", collections.Counter((p, shape_of(R, p, at)) for p, at in out)); return out


LETTERS = {"A": "0E11111F111111", "C": "0E11101010110E", "D": "1E11111111111E", "E": "1F10101E10101F", "G": "0E11101711110F", "I": "0E04040404040E", "M": "111B1515111111", "N": "11191513111111", "O": "0E11111111110E",
           "P": "1E11111E101010", "R": "1E11111E141211", "S": "0F10100E01011E", "T": "1F040404040404", "U": "1111111111110E", "V": "1111111111 0A04".replace(" ", ""), "W": "11111115151B11", ">": "10181C1E1C1810"}


def start_pictures(R, W, keys):
    """The start screen: the title as the first stage leaves it, with what one can choose. Three pictures: nothing saved; new game; go on."""
    s, _ = R.run(keys, 1); r = s[np.flatnonzero(s["part"] == 2)[-20]]; w, h, z = scenery.FILM; part, pal = int(r["part"]), int(r["pal"]); a = R.draw(R.items(r["list"]), w, h, s=z, back=R.draw(R.items(r["back"]), w, h, s=z)); a = np.minimum(a, 15)
    rgb = R.palette(part, pal).astype(int); light = int(np.bincount(a[:64].ravel(), minlength=16).argsort()[-16:][np.argmax(rgb.sum(1)[np.bincount(a[:64].ravel(), minlength=16).argsort()[-16:]])]); dark = int(np.bincount(a[136:, 8:96].ravel()).argmax()); demo = last_stage(s) < 8
    def write(p, row, text, left=1):
        for i, ch in enumerate(text):
            if ch != " ": g = bytes.fromhex(LETTERS[ch]); p[row * 8:row * 8 + 8, 8 * (left + i):8 * (left + i) + 8] = [[light if y < 7 and x and g[y] >> (5 - x) & 1 else dark for x in range(6)] + [dark] * 2 for y in range(8)]
    out = []
    for lines in ({17: "PRESS START"}, {16: ">NEW GAME", 18: " CONTINUE"}, {16: " NEW GAME", 18: ">CONTINUE"}):
        p = a.copy()
        for row, t in lines.items(): write(p, row, t)
        if demo: write(p, 18, "DEMO", 26)
        c = scenery.Scene(part, 0); c.pals[pal] = 1; c.light = 0; k = (part, 1 << 20 | len(out)); W.scenes[k] = c; W.made[k] = (p, {}, {}, {"film": []}, None, None); out.append(k)
    return out


def last_stage(s):
    """The last part that can be gone on with; the demo's last one is only a card."""
    m = int(s["part"].max()); return m if m == 8 else 2


def split3(a): return a[0], a[1] & 255, a[1] >> 8
def shape_of(R, part, at): d = R.about[part][at]; return (R.G.actors(R.res, R.G.PARTS[part]) if d[2] else R.G.PARTS[part][2]) << 16 | d[3]


def lead_sites(R, W, part):
    out = set(); lead = collections.defaultdict(collections.Counter)
    for k, (base, o, same, feature, mask, whole) in W.made.items():
        if k[0] == part:
            for q, v in feature.items():
                if isinstance(q, int): lead[q][v] += len([1 for s in same if s[0] == q])
    for (p, at), kd in W.kinds.items():
        if p == part and kd < LAYERS and R.operands(p, at) in lead[kd]: out.add(at)
    return out


def light_table(R, W):
    """Half the width of the light, in dots, for 17 sizes, every 4 dots down from its middle."""
    sites = [(p, at) for (p, at), k in W.kinds.items() if k == LIGHT]; out = []
    if not sites: return [0] * 17 * 24                          # (the demo has none)
    p = R.draw([(0, 0, shape_of(R, *sites[0]), 160, 160, 64, 255)], 320, 320, on=np.zeros((320, 320), np.uint8)); full = [(p[min(160 + 4 * i, 319)] != 0).sum() / 2 for i in range(40)]
    for z in range(17):
        for i in range(24): j = i * 16 / max(z, .01); out.append(min(255, round(full[int(j)] * z / 16)) if j < 39 else 0)
    print("light: half", full[0], "wide, down to", 4 * sum(v > 0 for v in full)); return out


_W = _R = None; NEAR = 6                 # of a tile's 64 dots


def scene_tiles(k):
    """(colours, {name: (tiles, sets, how often)}, {name: cells}, how many different tiles)"""
    base, out, same, feature, mask, whole = _W.made[k]; c = _W.scenes[k]; n = collections.Counter(); rgb = _R.palette(k[0], c.pals.most_common(1)[0][0]); all_ = {"base": (np.arange(len(cells(base))), cells(base), 50), **out}
    for cs, t, w in all_.values():
        for row in np.stack([(t == v).sum(1) for v in range(16)], 1).astype(np.uint8): n[row.tobytes()] += w
    C = pictures.Colours(rgb, n, c.light > 20); r = {}; own = set(); place = {}; whole_ = dict(feature.get("film", []))
    for name, (cs, t, w) in all_.items():
        if len(t):
            p, q, cnt = C.convert(t)
            for z in range(4): C.used[z] += cnt[q == z].sum(0) * w
            if name == "base": ground = p, q; there = [p.copy(), q.copy()]
            else:                                                    # what is all but the same as what is there stays
                on = there if name[0] == "film" else ground
                if name[0] == "film" and whole_[name[1]]: there = [v.copy() for v in ground]; on = there
                d = np.bitwise_count((p[:, :8] ^ on[0][cs, :8]) | (p[:, 8:] ^ on[0][cs, 8:])).sum(1); new = (d > NEAR) | (q != on[1][cs]) & (d + np.bitwise_count(p).sum(1) > 0); cs, p, q = cs[new], p[new], q[new]
                if name[0] == "film": on[0][cs] = p; on[1][cs] = q
            place[name] = cs; r[name] = p, q, w; own |= {x.tobytes() for x in p}
        else: place[name] = cs; r[name] = np.zeros((0, 16), np.uint8), np.zeros(0, int), w
    return k, (C, r, place, len(own))


if __name__ == "__main__": main()
