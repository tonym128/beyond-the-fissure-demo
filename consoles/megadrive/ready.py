"""Shapes drawn ahead of time for the Mega Drive, as ready.s puts them on a page: a column of 8 pixels at a time, from the top
down, 8 pixels in a long word. A shape that moves is there once for each of the 8 ways it can lie on the columns.

Which are made is chosen here too: those that save the most time for the space they take, as counted from the recorded
playthrough (uses.cpp). All others are drawn from their polygons while playing: slower, but the same.
"""
import collections, multiprocessing, os, struct
import numpy as np
import bake, shapes

W, H = 208, 160
TALL = 240      # lines at most of a shape that moves: main.c has this much room to cut one off at the top or bottom
TICK = 60000    # cycles there are for these shapes in a tick, about: copies, scripts and the picture's way to video memory take the rest
BYTE = 1.5      # cycles a byte has to save, in choosing how a column is made
ASIDE = .15 # how much what is only seen off the recorded path counts
FULL = [c * 0x11111111 for c in range(16)]
# where ready.s has the code for each: (bytes for each long word there, and how many of them)
SIZES = dict(solid=(2, TALL), copy=(2, TALL), edge=(10, TALL), again=(8, TALL), mix=(8, TALL), light=(4, TALL), through=(14, TALL), show=(4, TALL))
SINGLE = ("end", "skip", "colour", "keep")
CYCLES = dict(solid=12, copy=20, edge=54, again=40, mix=52, light=32, through=72, show=26); DATA = dict(solid=0, copy=4, edge=4, again=0, mix=8, light=4, through=4, show=0)
NEXT = 22       # cycles to get from one to the next


def entries():
    """{name: offset of the end of its code}: the code for n long words begins n times its size before that."""
    at, out = 0, {}
    for n, size in (("end", 14), ("skip", 8), ("colour", 8), ("keep", 10)): out[n] = at; at += size
    for n, (size, most) in SIZES.items(): at += size * most; out[n] = at; at += 6
    return out


AT = entries()


def op(name, n=0): return struct.pack(">H", AT[name] - (SIZES[name][0] * n if name in SIZES else 0))


def opaque(longs):
    """The cheapest way for [(mask, value)]: (bytes, cycles)."""
    best = {None: (0.0, None)} # colour in the register: (cost, the way there)
    states = {} # (what, colour, detail): (cost, way), of what may go on
    skip = 0
    for i, (m, v) in enumerate(longs):
        if not m: skip += 1; states = {}; continue
        if skip: best = {c: (cost + 12 + NEXT + 4 * BYTE, (w, "skip", skip)) for c, (cost, w) in best.items()}; skip = 0
        full = m == 0xFFFFFFFF; one = next((c for c in range(16) if v == m & FULL[c]), None); new = {}
        def offer(key, cost, way):
            if key not in new or cost < new[key][0]: new[key] = cost, way
        cheapest = min(best.items(), key=lambda b: b[1][0]); start = NEXT + 2 * BYTE
        kinds = ([("copy", None)] if full else [("mix", None)]) + ([("solid" if full else "edge", one)] if one is not None else []) + ([("again", (m, v))] if not full else [])
        for what, detail in kinds:
            each = CYCLES[what] + DATA[what] * BYTE
            for (w0, colour, d0), (cost, way) in states.items():
                if w0 == what and (d0 == detail): offer((what, colour, detail), cost + each, way)
            if what in ("solid", "edge"):
                if one in best: offer((what, one, detail), best[one][0] + start + each, (best[one][1], what, i))
                offer((what, one, detail), cheapest[1][0] + 12 + NEXT + 6 * BYTE + start + each, ((cheapest[1][1], "colour", one), what, i))
            else:
                extra = 24 + NEXT + 10 * BYTE if what == "again" else 0
                for c, (cost, way) in best.items(): offer((what, c, detail), cost + extra + start + each, ((way, "keep", detail) if extra else way, what, i))
        states = new; best = {}
        for (_, c, _), s in states.items():
            if c not in best or s[0] < best[c][0]: best[c] = s
    way = min(best.values(), key=lambda b: b[0])[1]; steps = []
    while way: way, what, x = way; steps.append((what, x))
    steps.reverse(); out, cycles = bytearray(), 0
    for k, (what, x) in enumerate(steps):
        cycles += NEXT
        if what == "skip": out += op(what) + struct.pack(">h", 4 * x); cycles += 12
        elif what == "colour": out += op(what) + struct.pack(">I", FULL[x]); cycles += 12
        elif what == "keep": out += op(what) + struct.pack(">II", x[0] ^ 0xFFFFFFFF, x[1]); cycles += 24
        else:
            end = next((y for w, y in steps[k + 1:] if w in SIZES), len(longs))
            while not longs[end - 1][0]: end -= 1
            out += op(what, end - x); cycles += CYCLES[what] * (end - x)
            for m, v in longs[x:end]:
                if what == "copy": out += struct.pack(">I", v)
                elif what == "edge": out += struct.pack(">I", m ^ 0xFFFFFFFF)
                elif what == "mix": out += struct.pack(">II", m ^ 0xFFFFFFFF, v)
    return bytes(out), cycles, len(longs) - skip


memory = {}


def column(longs):
    """[(mask, value, mask of what is lightened, mask of what shows the background)] from the top down: (bytes, cycles)"""
    if longs in memory: return memory[longs]
    out, cycles, at = b"", 60, 0
    if any(l[0] for l in longs): out, c, at = opaque([l[:2] for l in longs]); cycles += c
    for k, what in ((2, "light"), (3, "through")):
        y = 0
        while y < len(longs):
            if not longs[y][k]: y += 1; continue
            whole = k == 3 and longs[y][k] == 0xFFFFFFFF; step = "show" if whole else what
            n = next((i for i in range(y, len(longs)) if not longs[i][k] or (k == 3 and (longs[i][k] == 0xFFFFFFFF) != whole)), len(longs)) - y
            if y != at: out += op("skip") + struct.pack(">h", 4 * (y - at)); cycles += 12 + NEXT
            out += op(step, n) + (b"" if whole else b"".join(struct.pack(">I", l[k]) for l in longs[y:y + n])); cycles += NEXT + CYCLES[step] * n; at = y = y + n
    memory[longs] = (out + op("end") if out else b""), cycles
    return memory[longs]


def record(lines, lie=0):
    """The lines of a shape, moved right by `lie`: (bytes, cycles). Columns: how many, the first; lines: the first, how many; where each column is."""
    if not lines: return struct.pack(">hhhh", 0, 0, 0, 0), 100
    top, bottom = min(lines), max(lines); left = (min(r[0][0] for r in lines.values()) + lie) >> 3; right = (max(r[-1][1] for r in lines.values()) + lie) >> 3
    a = np.full((bottom - top + 1, (right - left + 1) * 8), 255, np.uint8)
    for y, rs in lines.items():
        for l, r, c in rs: a[y - top, l + lie - left * 8:r + lie - left * 8 + 1] = c
    a = a.reshape(len(a), -1, 8); place = 1 << np.arange(28, -4, -4, dtype=np.int64)
    parts = [((a < 16) * place).sum(2) * 15, (np.where(a < 16, a, 0) * place).sum(2), ((a == bake.LIGHT) * place).sum(2) * 8, ((a == bake.THROUGH) * place).sum(2) * 15]
    head, body, cycles = struct.pack(">hhhh", right - left + 1, left, top, len(a)), b"", 500; first = 8 + 2 * (right - left + 1); same = {}
    for x in range(right - left + 1):
        data, c = column(tuple(zip(*(p[:, x].tolist() for p in parts)))); cycles += c
        if data and data not in same: same[data] = first + len(body); body += data
        head += struct.pack(">H", same[data] if data else 0)
    if first + len(body) > 32767: return None, 0
    return head + body, cycles


def slow(polygons, d, zoom):
    """About how many cycles it takes to draw them while playing; what is beyond the screen is not drawn."""
    lines = lambda p: min(d[p + 1] * zoom / 64, 200) * .8; wide = lambda p: min(d[p] * zoom / 64, 320)
    return 900 + sum(1900 + (230 + wide(p) if c < 16 else 450 + 9 * wide(p)) * lines(p) for p, c, *_ in polygons)


def moving(lines):
    """Another may begin where a wide one ends, and where they are is rounded: no gap."""
    if not lines: return lines
    x1 = min(r[0][0] for r in lines.values()); x2 = max(r[-1][1] for r in lines.values())
    if x2 - x1 <= 64: return lines
    return {y: r[:-1] + [(r[-1][0], x2 + 1, r[-1][2])] if r[-1][1] == x2 and r[-1][2] < 16 else r for y, r in lines.items()}


def make(job):
    """All records of one shape: [(size, lie, bytes, cycles)]"""
    d, shape, place, sizes = job; baker = make.baker = getattr(make, "baker", None) or bake.Baker(W, H, 16); out = []
    if place: return [(0, 0, *record(baker.clip(baker.bake(d, shape, *place, sizes[0][0]))))]
    lines, last = None, None; box = baker.extent(d, shape); high = box[3] - box[1] if box else 0
    for size, lie in sizes:
        if high * size / 64 * H / 200 >= TALL: continue
        if size != last: lines, last = moving(baker.bake(d, shape, 0, 0, size)), size
        if lines and (max(lines) - min(lines) >= TALL): continue
        out.append((size, lie, *record(lines, lie)))
    memory.clear()
    return out


def choose(res, keys, rooms, uses, space):
    """keys: [(segment, shape, place, size)]. Gives {key: {(size, how it lies): bytes}} for what is worth its space, {segment: (polygons, {shape: where})}, and what to say about it."""
    baker = bake.Baker(W, H, 16); X = lambda v: baker.kx[max(-1024, min(v, 2047)) + 1024]
    cost, load, jobs = {}, collections.Counter(), []
    for key in keys:
        seg, shape, place, zoom = key; polygons = list(baker.polygons(res[seg], shape, 0, 0)); at = {}
        for (x, y, size), n in uses.get(key, {}).items():
            size = min(max(size, 0), 1100); way = (0 if place else size, 0 if place else X(x) & 7)
            for stretch, times in n: at.setdefault(way, []).append((stretch, times)); load[stretch] += times * slow(polygons, res[seg], size)
        cost[key] = polygons, at
        sizes = [(zoom, 0)] if place and zoom is not None else [] if zoom is None and place else [(zoom, l) for l in range(8)] if zoom is not None else sorted(w for w in at if w[0])
        jobs.append((res[seg], shape, place if zoom is not None else None, sizes if zoom is not None or not place else sorted(w for w in at if w[0])))
    with multiprocessing.Pool(6) as pool: made = pool.map(make, jobs, 4)
    items = []
    for key, ways in zip(keys, made):
        polygons, at = cost[key]
        for size, lie, data, cycles in ways:
            if data is None: continue
            here = at.get((0 if key[2] else size, lie), ()); gain = slow(polygons, res[key[0]], size or key[3] or 64) - cycles
            if gain > 0: items.append((key, (size, lie), data, gain, here))
    # Where there is still too much to do after choosing, time counts for more, and it is chosen again.
    now, best, heavy = dict(load), None, {s: 0 for s in load}
    for turn in range(12):
        for s in load: heavy[s] = max(heavy[s] * .8, min(max(now[s] / 100 / TICK, .05) ** 2, 40) * (1 if s < shapes.ELSEWHERE else ASIDE))
        worth = lambda i: i[3] * (sum((120 if i[0] in rooms else heavy[s]) * t for s, t in i[4]) + .5)
        order = sorted(((worth(i), i) for i in items), key=lambda w: (-w[0] / (len(w[1][2]) + 8), str(w[1][:2]))); spare = 0
        while True:
            done, left, same = {k: {} for k in keys}, space - spare, set(); now = collections.Counter(load)
            for w, (key, way, data, gain, here) in order:
                n = 8 + (0 if data in same else len(data))
                if n > left: continue
                left -= n; done[key][way] = data; same.add(data)
                for s, t in here: now[s] -= gain * t
            need = {}
            for k in keys:
                if (k[2] and not done[k]) or (not k[2] and (k[3] is None or len(done[k]) < 8)): need.setdefault(k[0], set()).add(k[1])
            stay = {s: baker.only(res[s], sorted(v)) for s, v in need.items()}; size = sum(len(d) + 2 for d, _ in stay.values())
            if size <= spare: break
            spare = size + 1000
        over = sum(max(v / 100 / TICK - 1, 0) * (1 if s < shapes.ELSEWHERE else ASIDE) for s, v in now.items())
        if best is None or over < best[0]: best = over, done, stay, size, left, sorted(((round(v / 100 / TICK, 1), s * 100) for s, v in now.items()), reverse=True)[:8]
    over, done, stay, size, left, most = best
    if os.environ.get("BTF_WHY"):
        why = collections.Counter(); a, b = map(int, os.environ["BTF_WHY"].split(","))
        have = {(k, *w) for k, v in done.items() for w in v}
        for k in keys:
            for w, n in cost[k][1].items():
                t = sum(t for s, t in n if a <= s * 100 < b)
                if t and (k, *w) not in have: why[k] += t * slow(cost[k][0], res[k[0]], w[0] or 64) / (b - a) / TICK
        sizes = {}
        for i in items: sizes.setdefault(i[0], []).append(len(i[2]))
        for k, v in why.most_common(25): print(k, round(v, 2), "ticks a tick;", len(cost[k][0]), "polygons;", len(cost[k][1]), "ways drawn;", len(done[k]), "ready; bytes each", sorted(sizes.get(k, [0]))[len(sizes.get(k, [0])) // 2])
    fixed = sum(1 for k in keys if k[2]); say = f"shapes: {sum(1 for k in keys if k[2] and done[k])} of {fixed} that stay in place are ready, {sum(len(v) for k, v in done.items() if not k[2])} ways to lie of {len(keys) - fixed} that move; {len(items) - sum(map(len, done.values()))} did not fit (most left to do, in ticks' worth: {', '.join(f'{v} at {s}' for v, s in most)}); {size} bytes of polygons, {left} bytes left"
    return done, stay, say


def assembly():
    """The part of ready.s that is the same thing many times over."""
    dispatch = "        move.w  (a1)+,d0\n        jmp     (a2,d0.w)\n"
    body = dict(solid="move.l d7,(a0)+", copy="move.l (a1)+,(a0)+", edge="move.l (a0),d1; eor.l d7,d1; and.l (a1)+,d1; eor.l d7,d1; move.l d1,(a0)+", again="move.l (a0),d1; and.l d2,d1; or.l d3,d1; move.l d1,(a0)+",
        mix="move.l (a0),d1; and.l (a1)+,d1; or.l (a1)+,d1; move.l d1,(a0)+", light="move.l (a1)+,d1; or.l d1,(a0)+", through="move.l (a0,d5.l),d1; move.l (a0),d4; eor.l d4,d1; and.l (a1)+,d1; eor.l d4,d1; move.l d1,(a0)+", show="move.l (a0,d5.l),(a0)+")
    out = ""
    for n, (size, most) in SIZES.items():
        out += f"        .rept   {most}\n" + "".join(f"        {i.strip()}\n" for i in body[n].split(";")) + f"        .endr\nready_{AT[n]}_{n}:\n" + dispatch
    return out
