"""The game's shapes as the Master System and Game Gear draw them: in columns of 8 pixels, for each of the 8 ways a shape can lie on them.

A record, never crossing a bank of 16 KB:  .db columns; and for each column 7 bytes: which one, from the shape's own (signed);
   its first line, from the shape's own (signed); its lines; the bank and address of its data; 0.
A column's data is pieces, from the top down: .db kind << 4 | colour, lines; and for each line
   0 nothing           1 full, of one colour: nothing more         2 one colour: which pixels
   3 full: 4 planes    4 which pixels, 4 planes                    5 what to lighten
   6 what shows page 0 through itself                              7 all at once: 4's 5 bytes, 5's, 6's
"""
import numpy as np

SIZE = [0, 0, 1, 4, 5, 1, 1, 7]
LIGHT = 16
COLUMN = 7


def planes(real):
    return bytes(sum(m for m, c in real if c >> p & 1) for p in range(4))


def pieces(lines):
    """{line: [(which pixels, colour)]} of one column, as data. Its lines are taken from the first one on."""
    top, end = min(lines), max(lines); out = bytearray(); now = None
    for y in range(top, end + 1):
        l = lines.get(y, []); real = [(m, c) for m, c in l if c < LIGHT]; mask = sum(m for m, _ in real); data = b""
        light, through = (sum(m for m, c in l if c == k) for k in (LIGHT, LIGHT + 1)); one = len({c for _, c in real}) == 1
        if not l: kind = 0
        elif not real and not through: kind, data = 5, bytes([light])
        elif not real and not light: kind, data = 6, bytes([through])
        elif light or through: kind, data = 7, bytes([mask]) + planes(real) + bytes([light, through])
        elif one: kind = (1 if mask == 255 else 2) | real[0][1] << 8; data = b"" if mask == 255 else bytes([mask])
        elif mask == 255: kind, data = 3, planes(real)
        else: kind, data = 4, bytes([mask]) + planes(real)
        if kind != now or out[count] == 255:
            out += bytes([(kind & 15) << 4 | kind >> 8, 0]); count = len(out) - 1; now = kind
        out[count] += 1; out += data
    return top, end - top + 1, bytes(out)


def columns(lines):
    """{line: [(left, right, colour)]} as [(column, top, lines, data)]."""
    cols = {}
    for y, runs in lines.items():
        for a, b, c in runs:
            for col in range(a >> 3, (b >> 3) + 1):
                m = (255 >> max(a - col * 8, 0)) & (255 << max(col * 8 + 7 - b, 0)) & 255
                cols.setdefault(col, {}).setdefault(y, []).append((m, c))
    return [(col, *pieces(ls)) for col, ls in sorted(cols.items())]


class Cartridge:
    """Pieces of data in banks of 16 KB; the same one is kept once."""
    def __init__(self, first, most=256):
        self.banks = [bytearray() for _ in range(first)]; self.most, self.first, self.known, self.open = most, first, {}, []

    def put(self, data, align=1):
        """(bank, address in slot 1)"""
        data = bytes(data)
        if data in self.known: return self.known[data]
        assert len(data) <= 0x4000, len(data)
        for n in self.open:
            if len(self.banks[n]) + len(data) <= 0x4000: break
        else:
            n = len(self.banks); self.banks.append(bytearray()); self.open.append(n); assert n < self.most, "too large for the cartridge"
        b = self.banks[n]; at = self.known[data] = n, 0x4000 + len(b); b += data
        if len(b) > 0x3FC0: self.open.remove(n)
        elif len(self.open) > 12: self.open.pop(0)
        return at

    def record(self, lines):
        cols = columns(lines); r = bytearray([len(cols)])
        for col, top, n, data in cols:
            assert -128 <= col < 128 and -128 <= top < 128 and n < 256, (col, top, n)
            bank, at = self.put(data); r += bytes([col & 255, top & 255, n, bank, at & 255, at >> 8, 0])
        return bytes(r)


def moved(lines, p):
    return {y: [(a + p, b + p, c) for a, b, c in r] for y, r in lines.items()}


def mover(cart, lines):
    """.dw size of a record; .dw lines to add to where it is; then the shape's records for each way it can lie."""
    down = 0
    if lines and (min(lines) < -128 or max(lines) > 126): # what is large can be far from its 0, 0. A record holds 255 lines: the first ones, if there are more
        down = min(lines) + 128; lines = {y - down: r for y, r in lines.items() if y - down <= 126}
    records = [cart.record(moved(lines, p)) for p in range(8)]; size = max(map(len, records))
    return cart.put(size.to_bytes(2, "little") + (down & 0xFFFF).to_bytes(2, "little") + b"".join(r + bytes(size - len(r)) for r in records))
