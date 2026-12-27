"""The plain cartridge's shapes, drawn ahead of time (../bake.py), as redraw.s reads them.

A record begins with its kind:
0, always in the same place: .word 0; .byte first and last column, first and last row, in tiles; .word 0; and for each row where its entries are, sorted by column.
   An entry: where in the page; what (0: whole tiles, 2 to 16: 1 to 8 lines with what to keep, 18 to 32: lines of a
   tile's full width, 34: a tile of the background, 36: a tile to lighten, 38 to 52: 1 to 8 lines with what to keep, the rest shows the
   background, 54 to 68: lines with what to lighten,
   70: tiles of one colour: where in PLAIN they are, and bytes, 72 to 86: 1 to 8 lines of one colour: that * 2,
   and what to keep); its size; then the tiles, or the lines' words. A word of $FFFF ends the row.
2, moves: .word 2, first x, width - 1, first y, lines; and for each line a byte with the number of runs, 3 bytes each: first and
   last x from the first x on, colour.
6, moves, and is ready as tiles for some of the ways it can lie on them: the first 10 bytes as in kind 2; 4 bytes the address of
   its lines; 64 bytes, by x & 7 | (y & 7) << 3: 0, or which of the addresses after it. There is a record as of kind 0, whose
   columns and rows are from the tile of its 0, 0 on, and whose places are from the first of them on.
4, drawn while playing, as it changes its size or is seldom drawn: .word 4, left, top, right, bottom in the game's units; where its
   polygons are: 4 bytes the segment, 2 bytes in it.
"""
import struct

W, H, ROW = 224, 160, 896
TILES = 78 # bytes of a record of kind 6 without its addresses
BASE, BANK = 0xC00000, 0x10000 # where the cartridge is
ASIDE = .1 # how much what is only seen off the recorded path counts
TICK = 60000 # cycles for drawing in a tick, about


def lie(x, y): return x & 7, y & 7
def slow(d, p, zoom): return 1500 + 330 * d[p + 1] * zoom // 64 # a polygon, drawn while playing


def known(places, other):
    """The table of a shape's exact places: {(x, y, size): address}, and what to use elsewhere."""
    return struct.pack("<HI", len(places), other) + b"".join(struct.pack("<hhhI", *p, places[p]) for p in sorted(places))


def colour_of(l):
    """Of a line's (mask, word, word), if it is one."""
    c = 0
    for i, v in enumerate((l[1] & 255, l[1] >> 8, l[2] & 255, l[2] >> 8)):
        if v == l[0]: c |= 1 << i
        elif v: return None
    return c


def plain_tiles():
    """A line of tiles of each colour."""
    return b"".join(bytes([255 * (c & 1), 255 * (c >> 1 & 1)] * 8 + [255 * (c >> 2 & 1), 255 * (c >> 3 & 1)] * 8) * (W // 8) for c in range(16))


def time_of(lines):
    """About how many cycles they take as a record of kind 2."""
    return 400 + sum(60 + sum(330 + 60 * (b // 8 - a // 8) if c >= 16 else 215 + 24 * (b // 8 - a // 8) for a, b, c in r) for r in lines.values())


def runs(lines, joins=False):
    ys = sorted(lines)
    x1 = min(r[0][0] for r in lines.values()); x2 = max(r[-1][1] for r in lines.values())
    if joins and x2 - x1 > 64: # another may begin where this one ends, and where they are is rounded: no gap
        x2 += 1; lines = {y: r[:-1] + [(r[-1][0], x2, r[-1][2])] if r[-1][1] == x2 - 1 and r[-1][2] < 16 else r for y, r in lines.items()}
    if x2 - x1 > 255: return None
    out = bytearray(struct.pack("<HhHhH", 2, x1, x2 - x1, ys[0], ys[-1] - ys[0] + 1))
    for y in range(ys[0], ys[-1] + 1):
        r = lines.get(y, [])
        out.append(len(r))
        for a, b, c in r: out += bytes([a - x1, b - x1, c])
    return bytes(out)


def tiles(record, lines, lies):
    """record: one of kind 2, at address `lines`. lies: {x & 7 | (y & 7) << 3: the address of its tiles}"""
    which = {l: i + 1 for i, l in enumerate(sorted(lies))}
    return struct.pack("<H", 6) + record[2:10] + struct.pack("<I", lines) + bytes(which.get(l, 0) for l in range(64)) + b"".join(struct.pack("<I", lies[l]) for l in sorted(lies))


def fixed(lines, base, moves=False):
    """The record, to be put at address `base` of its bank; and about how long it takes. moves: lines are from the start of a tile on."""
    if not lines: return struct.pack("<HBBBBH", 0, 0, 0, 255, 0, 0), 100
    cost = 400
    odd = {} # (row, column): what is masked of 8 lines, for LIGHT and THROUGH
    for y, rs in lines.items():
        for a, b, c in rs:
            if c < 16: continue
            for tx in range(a >> 3, (b >> 3) + 1): odd.setdefault((y >> 3, tx), ([0] * 8, [0] * 8))[c > 16][y & 7] |= (0xFF >> max(a - tx * 8, 0)) & (0xFF00 >> min(b - tx * 8 + 1, 8)) & 0xFF
    tiles = {} # (row, column): 8 lines of (mask, word, word)
    for y, rs in lines.items():
        for a, b, c in rs:
            if c >= 16: continue
            for tx in range(a >> 3, (b >> 3) + 1):
                m = (0xFF >> max(a - tx * 8, 0)) & (0xFF00 >> min(b - tx * 8 + 1, 8)) & 0xFF
                t = tiles.setdefault((y >> 3, tx), [[0, 0, 0] for _ in range(8)])[y & 7]
                t[0] |= m
                t[1] |= m * (c & 1) | (m * (c >> 1 & 1)) << 8
                t[2] |= m * (c >> 2 & 1) | (m * (c >> 3 & 1)) << 8
    xs = [r[i] for rs in lines.values() for r in rs for i in (0, 1)]; left, right = min(xs) >> 3, max(xs) >> 3; top = min(lines) >> 3
    rows = range(min(lines) >> 3, (max(lines) >> 3) + 1)
    head = 8 + 2 * len(rows)
    body, starts = bytearray(), []
    for ty in rows:
        starts.append(base + head + len(body))
        whole = plain = None # the entry of whole tiles that may go on
        cost += 60
        for tx in range(left, right + 1):
            t = tiles.get((ty, tx))
            at = (ty - top) * ROW + (tx - left) * 32 if moves else ty * ROW + tx * 32
            for through, m in enumerate(odd.get((ty, tx), ())):
                if not any(m): continue
                whole = None; y = 0
                if all(l == 255 for l in m): cost += 320 if through else 160; body += struct.pack("<HHH", at, 34 if through else 36, 6); continue
                while y < 8:
                    if not m[y]: y += 1; continue
                    n = next((i for i in range(y, 8) if not m[i]), 8) - y
                    cost += 190 + 56 * n if through else 60 + 18 * n
                    body += struct.pack("<HHH", at + y * 2, (36 if through else 52) + 2 * n, 6 + 2 * n) + b"".join(struct.pack("<H", (l ^ 255) * 257 if through else l << 8) for l in m[y:y + n]); y += n
            if not t: whole = None; continue
            if all(l[0] == 255 for l in t) and all(l == t[0] and l[1] & 255 in (0, 255) and l[1] >> 8 in (0, 255) and l[2] & 255 in (0, 255) and l[2] >> 8 in (0, 255) for l in t):
                c = (t[0][1] & 1) | (t[0][1] >> 8 & 1) << 1 | (t[0][2] & 1) << 2 | (t[0][2] >> 8 & 1) << 3; cost += 38
                if plain and plain[1] == c and plain[2] == tx: body[plain[0]:plain[0] + 2] = struct.pack("<H", 32 * (plain[3] + 1)); plain = plain[0], c, tx + 1, plain[3] + 1
                else: cost += 130; body += struct.pack("<HHHHH", at, 70, 10, c * W // 8 * 32, 32); plain = len(body) - 2, c, tx + 1, 1
                whole = None
                continue
            if all(l[0] == 255 for l in t):
                data = b"".join(struct.pack("<H", l[1]) for l in t) + b"".join(struct.pack("<H", l[2]) for l in t)
                cost += 38
                if whole is None: cost += 90; whole = len(body); body += struct.pack("<HHH", at, 0, 6)
                body += data; body[whole + 4:whole + 6] = struct.pack("<H", len(body) - whole)
                continue
            whole = None
            y = 0
            while y < 8:
                if not t[y][0]: y += 1; continue
                e = y
                while e < 8 and t[e][0]: e += 1
                full = [l[0] == 255 for l in t[y:e]]
                n = next((i for i, f in enumerate(full) if f != full[0]), len(full))
                if not full[0] or n < 3: # a few full lines are not worth an entry of their own
                    n = 0
                    while n < len(full) and not (all(full[n:n + 4]) and len(full) - n >= 4): n += 1
                    n = max(n, 1); one = {colour_of(l) for l in t[y:y + n]}
                    if len(one) == 1 and None not in one and n > 1: # only what to keep, and the colour
                        cost += 90 + 54 * n; body += struct.pack("<HHHH", at + y * 2, 70 + 2 * n, 8 + 2 * n, 2 * one.pop()) + b"".join(struct.pack("<H", (l[0] ^ 255) * 257) for l in t[y:y + n]); y += n
                        continue
                    cost += 55 + 48 * n
                    body += struct.pack("<HHH", at + y * 2, 2 * n, 6 + 6 * n)
                    for m, a, b in t[y:y + n]: body += struct.pack("<HHH", (m ^ 255) * 257, a, b)
                else:
                    cost += 55 + 30 * n
                    body += struct.pack("<HHH", at + y * 2, 16 + 2 * n, 6 + 4 * n)
                    for m, a, b in t[y:y + n]: body += struct.pack("<HH", a, b)
                y += n
        body += b"\xff\xff"
    rec = struct.pack("<HbbbbH", 0, left, right, rows[0], rows[-1], 0)
    return rec + b"".join(struct.pack("<H", s) for s in starts) + bytes(body), cost


def live(box, segment, at):
    return struct.pack("<HhhhhIH", 4, *(box or (0, 0, 0, 0)), segment, at)
