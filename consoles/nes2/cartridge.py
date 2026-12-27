"""The cartridge: banks of 8 KB, and the shapes as the engine paints them.

A shape's record: how many columns of 8 pixels; for each: which one and its first line, from the shape's own (signed), its lines, and where its data is
(bank, address). A column's data is runs of up to 16 lines: a byte, lines - 1 in its high half, 8: all lines are alike, 4: it begins with a
colour that fills them, and how many masks follow (0 to 3); then the colours (32: it fills much); then a mask's byte for each line, one mask after the other.
"""
BANK = 0x2000
MASKS, FULL, ALIKE, MUCH = 3, 4, 8, 32
RUN = 5                                # what a run costs in time, as bytes


def bits(m): return bin(m).count("1")


def columns(lines, p):
    """{column: {line: {colour: mask}}} of a shape that lies p pixels to the right."""
    out = {}
    for y, runs in lines.items():
        for a, b, c in runs:
            a += p; b += p
            for col in range(a >> 3, (b >> 3) + 1):
                m = (255 >> max(a - col * 8, 0)) & (255 << max(col * 8 + 7 - b, 0)) & 255; d = out.setdefault(col, {}).setdefault(y, {}); d[c] = d.get(c, 0) | m
    return out


def run_of(part):
    """The shortest run for these lines: (cost, bytes)."""
    n = len(part); total = {}
    for l in part:
        for c, m in l.items(): total[c] = total.get(c, 0) + bits(m)
    if not total: return 1, bytes([(n - 1) << 4])
    order = sorted(total, key=lambda c: (-total[c], c)); full = all(sum(l.values()) == 255 for l in part) and order[0] < 16
    use = order[:MASKS + full]; alike = all(l == part[0] for l in part)
    if len(use) < len(order): # more colours than a tile can show: the least of them are given to the first
        part = [{**{c: m for c, m in l.items() if c in use}, use[0]: sum(m for c, m in l.items() if c not in use[1:])} for l in part]
    masks = use[1:] if full else use
    much = {c: sum(bits(l.get(c, 0)) for l in part) * 8 >= 14 * n for c in use} # fills a good part of the tiles it is on
    if full: much[use[0]] = n > 1
    b = bytearray([(n - 1) << 4 | (ALIKE if alike else 0) | (FULL if full else 0) | len(masks)]) + bytes(c | (MUCH if much[c] and c < 16 else 0) for c in use)
    for c in masks: b += bytes(l.get(c, 0) for l in (part[:1] if alike else part))
    return len(b) + RUN + (len(masks) * (.3 * n + 1.5)), bytes(b)


def column(ls):
    """A column's (first line, lines, data)."""
    top, end = min(ls), max(ls) + 1; part = [ls.get(y, {}) for y in range(top, end)]; n = len(part); best = [(0, None, b"")] + [None] * n
    for i in range(n):
        for k in range(1, min(16, n - i) + 1):
            cost, b = run_of(part[i:i + k]); new = best[i][0] + cost
            if best[i + k] is None or new < best[i + k][0]: best[i + k] = new, i, b
            if k > 1 and cost > 200: break
    out, i = [], n
    while i: out.append(best[i][2]); i = best[i][1]
    return top, n, b"".join(reversed(out))


class Cartridge:
    def __init__(self, most): self.banks, self.most, self.known, self.open = [], most, {}, []

    def put(self, data, base=0x8000):
        """(bank, address); the same data is kept once."""
        data = bytes(data)
        if (data, base) in self.known: return self.known[data, base]
        assert len(data) <= BANK, len(data)
        for n in self.open:
            if len(self.banks[n]) + len(data) <= BANK: break
        else:
            n = len(self.banks); self.banks.append(bytearray()); self.open.append(n)
            if n >= self.most: raise OverflowError
        b = self.banks[n]; at = self.known[data, base] = n | 0x80, base + len(b); b += data
        if len(b) > BANK - 12: self.open.remove(n)
        elif len(self.open) > 24: self.open.pop(0)
        return at

    def used(self): return sum(map(len, self.banks))

    def record(self, cols):
        r = bytearray([len(cols)])
        for col, (top, n, data) in sorted(cols.items()):
            assert -128 <= col < 128 and -128 <= top < 128 and n < 256, (col, top, n)
            bank, at = self.put(data); r += bytes([col & 255, top & 255, n, bank, at & 255, at >> 8])
        return bytes(r)
