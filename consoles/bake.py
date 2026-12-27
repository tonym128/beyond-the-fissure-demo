"""Draws the game's shapes ahead of time, for consoles too slow to do it while playing.

Every instruction of the scripts that draws something is found. Where it always draws in the same place the shape is
drawn there, else at 0, 0, to be moved. What comes out are the lines of the shape as runs of one colour that do not
overlap, so nothing is drawn that something else in the shape would cover.
"""
import numpy as np

LIGHT, THROUGH, EMPTY = 16, 17, 255 # LIGHT lightens what is there; THROUGH shows the background page
SIZE = {0: 3, 1: 2, 2: 2, 3: 3, 5: 0, 6: 0, 0xb: 2, 0xc: 3, 0xd: 1, 0xe: 2, 0xf: 2, 0x10: 1, 0x11: 0, 0x12: 5, 0x13: 2, 0x14: 3, 0x15: 3, 0x16: 3, 0x17: 3, 0x18: 5, 0x19: 2, 0x1a: 5}
MX, MY = 1200, 900 # where 0, 0 is on the canvas


def word(d, p): return d[p] << 8 | d[p + 1]
def signed(v): return v - 65536 if v & 32768 else v


def draws(code):
    """(where the shape's number is, in 15 bits?, from the actors?, shape, (x, y) or None, size in 64ths or None, once?) for everything a script draws.
    Once: only ever onto a page other than the one shown, as rooms are."""
    todo, seen, out = [(0, 1)], set(), {}
    def found(q, *what): out[q] = (*what, page != 1 and (q not in out or out[q][-1]))
    while todo:
        p, page = todo.pop()
        while (p, page) not in seen:
            seen.add((p, page)); o = code[p]; q = p; p += 1
            if o & 0x80:
                x, y = code[p + 1], code[p + 2]
                if y > 199: x += y - 199; y = 199
                found(q, True, False, (word(code, q) << 1) & 0xFFFF, (x, y), 64); p += 3
            elif o & 0x40:
                at = (word(code, p) << 1) & 0xFFFF; p += 2; x = y = None
                if o & 0x20: x = code[p] + (256 if o & 0x10 else 0); p += 1
                elif o & 0x10: p += 1
                else: x = signed(word(code, p)); p += 2
                if o & 8: y = code[p]; p += 1
                elif o & 4: p += 1
                else: y = signed(word(code, p)); p += 2
                zoom = {1: None, 2: code[p]}.get(o & 3, 64); p += o & 3 in (1, 2)
                found(q + 1, False, o & 3 == 3, at, None if x is None or y is None else (x, y), zoom)
            elif o == 7: p = word(code, p)
            elif o == 4: todo.append((word(code, p), page)); p += 2
            elif o in (8, 9): todo.append((word(code, p + 1), page)); p += 3
            elif o == 0xa: p += 4 if code[p] & 0x40 and not code[p] & 0x80 else 3; todo.append((word(code, p), page)); p += 2
            else:
                if o == 0xd: page = 0 if code[p] in (0, 3) else 1 # all that matters here
                p += SIZE[o]
                if o in (5, 0x11): break
    return [(q, *out[q]) for q in sorted(out)]


class Baker:
    def __init__(self, w, h, inverse_bits=15):
        self.w, self.h, self.bits = w, h, inverse_bits
        self.kx = [min(max((x * w * 2 + 320) // 640, -w * 4), w * 4) for x in range(-1024, 2048)]
        self.ky = [min(max((y * h * 2 + 200) // 400, -h * 4), h * 4) for y in range(-1024, 2048)]
        self.canvas = np.full((2 * MY, 2 * MX), EMPTY, np.uint8)

    def polygons(self, bank, at, x, y, colour=0xFF, zoom=64):
        """What a shape is made of: (polygon's data, colour, x, y), in order."""
        kind = bank[at]; at += 1
        if kind >= 0xC0: yield at, (kind & 0x3F if colour & 0x80 else colour), x, y; return
        if kind & 0x3F != 2: return
        x -= bank[at] * zoom >> 6; y -= bank[at + 1] * zoom >> 6; left = bank[at + 2]; at += 3
        for _ in range(left + 1):
            to = word(bank, at); cx, cy = x + (bank[at + 2] * zoom >> 6), y + (bank[at + 3] * zoom >> 6); at += 4; c = 0xFF
            if to & 0x8000: c = bank[at] & 0x7F; at += 2
            yield from self.polygons(bank, (to << 1) & 0xFFFF, cx, cy, c, zoom)

    @staticmethod
    def only(bank, shapes):
        """What of a file of polygons these shapes need: (a smaller file, {shape: where it is in that})."""
        at, out = {}, bytearray(2)
        def size(p):
            k = bank[p]
            if k >= 0xC0: return 4 + 2 * bank[p + 3]
            if k & 0x3F != 2: return 1
            q = p + 4
            for _ in range(bank[p + 3] + 1): q += 6 if bank[q] & 0x80 else 4
            return q - p
        def take(p):
            if p in at: return at[p]
            n = at[p] = len(out); out.extend(bank[p:p + size(p)]); out.extend(bytes(len(out) % 2))
            if bank[p] < 0xC0 and bank[p] & 0x3F == 2:
                q = 4
                for _ in range(bank[p + 3] + 1):
                    to = word(bank, p + q); new = take((to << 1) & 0xFFFF) >> 1 | to & 0x8000; out[n + q:n + q + 2] = bytes([new >> 8, new & 255]); q += 6 if to & 0x8000 else 4
            return n
        r = {s: take(s) for s in shapes}; assert len(out) <= 65536
        return bytes(out), r

    def extent(self, bank, at):
        """Its left, top, right and bottom in the game's own units, around 0, 0; None for a shape of nothing."""
        box = [(x - (bank[p] >> 1), y - (bank[p + 1] >> 1), x - (bank[p] >> 1) + bank[p], y - (bank[p + 1] >> 1) + bank[p + 1]) for p, _, x, y in self.polygons(bank, at, 0, 0)]
        return (min(b[0] for b in box), min(b[1] for b in box), max(b[2] for b in box), max(b[3] for b in box)) if box else None

    def _put(self, y, l, r, c):
        l = max(l, -MX); r = min(r, MX - 1)
        if l > r or not -MY <= y < MY: return
        s = self.canvas[y + MY, l + MX:r + MX + 1]
        if c == LIGHT: s[s < 16] |= 8; s[s == EMPTY] = LIGHT
        else: s[:] = min(c, THROUGH)
        b = self.box; b[0] = min(b[0], l); b[1] = min(b[1], y); b[2] = max(b[2], r); b[3] = max(b[3], y)

    def bake(self, bank, at, x, y, zoom=64):
        """The shape at x, y as {line: [(left, right, colour)]}, in pixels of this console. Lines can be beyond the picture."""
        self.box = [9999, 9999, -9999, -9999]
        X = lambda v: self.kx[v + 1024]; Y = lambda v: self.ky[v + 1024]
        for p, c, px, py in self.polygons(bank, at, x, y, zoom=zoom):
            bw, bh, n = bank[p] * zoom >> 6, bank[p + 1] * zoom >> 6, bank[p + 2]; ox, oy = px - (bw >> 1), py - (bh >> 1)
            if n < 4 or n > 50 or not (-1024 <= ox and ox + bw < 2048 and -1024 <= oy and oy + bh < 2048): continue
            if bw == 0 and bh == 1 and n == 4: self._put(Y(py), X(px), X(px), c); continue
            xs = [X(ox + (bank[p + 3 + i * 2] * zoom >> 6)) for i in range(n)]; ys = [Y(oy + (bank[p + 4 + i * 2] * zoom >> 6)) for i in range(n // 2)]
            if ys[-1] == ys[0]: self._put(ys[0], min(xs), max(xs), c); continue
            for i in range(n // 2 - 1):
                h = ys[i + 1] - ys[i]
                if h <= 0: continue
                inv = 0 if h == 1 else (1 << self.bits) // h << 16 - self.bits
                a, b = (xs[n - 1 - i] << 16) + 0x7FFF, (xs[i] << 16) + 0x8000
                da, db = (xs[n - 2 - i] - xs[n - 1 - i]) * inv, (xs[i + 1] - xs[i]) * inv
                for k in range(h): self._put(ys[i] + k, a >> 16, b >> 16, c); a += da; b += db
        l, t, r, b = self.box; lines = {}
        if l > r: return lines
        part = self.canvas[t + MY:b + MY + 1, l + MX:r + MX + 1]
        for k, row in enumerate(part):
            ends = np.flatnonzero(np.diff(row)) + 1
            runs = [(l + int(s), l + int(e) - 1, int(row[s])) for s, e in zip([0, *ends], [*ends, len(row)]) if row[s] != EMPTY]
            if runs: lines[t + k] = runs
        part[:] = EMPTY
        return lines

    def clip(self, lines):
        """Only what is in the picture."""
        out = {}
        for y, runs in lines.items():
            if 0 <= y < self.h:
                runs = [(max(l, 0), min(r, self.w - 1), c) for l, r, c in runs if r >= 0 and l < self.w]
                if runs: out[y] = runs
        return out
