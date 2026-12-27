#!/usr/bin/env python3
"""Writes the game as PICO-8 cartridges: pack.py ORIGINAL_DIR OUT_DIR [KEYS_FILE]. With a file of keys, for the tests: it plays them.

The first cartridge is the program, the others hold data only: one deflated stream for each part of the game, with
  a head    32 palettes of 16 of the console's colours, then 64 of its sound effects
  a script  the game's own, with its instructions laid out anew (see main.lua) and nothing in it that is never reached
  shapes    lists of polygons, as every script drawing is one shape; and the polygons, without the corners nobody can see at 128 x 80
Everything is in blocks of 8 KB, as a string can't be longer than 32767 here and memory is 2 MB."""
import importlib.util, itertools, re, struct, sys, zlib
from pathlib import Path
import numpy as np

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("original", HERE.parent / "megadrive/pack.py") # reads the game's files
G = importlib.util.module_from_spec(spec); spec.loader.exec_module(G)
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(G.ROOT / "tools"))
import sounds, colours
OUT = G.OUT
BLOCK, CART = 8192, 0x3100 + 0x1100 # not the music's bytes: the text form of a cartridge can't hold all of them
SIZE = {0: 3, 1: 2, 2: 2, 3: 3, 5: 0, 6: 0, 0xb: 2, 0xc: 3, 0xd: 1, 0xe: 2, 0xf: 2, 0x10: 1, 0x11: 0, 0x12: 5, 0x13: 2, 0x14: 3, 0x15: 3, 0x16: 3, 0x17: 3, 0x18: 5, 0x19: 2, 0x1a: 5}
LENGTH = [4, 3, 3, 4, 3, 1, 1, 3, 4, 4, 6, 2, 4, 2, 3, 3, 2, 1, 0, 3, 4, 4, 3, 3, 3, 3, 0] # ... and how long they are in ours, with the operation
HALF = 32768 # what a string can hold
s16 = lambda v: (v + 0x8000 & 0xFFFF) - 0x8000


def read(code):
    """{address: (operation, bytes after it, next address)} for every instruction that can be reached."""
    todo, seen = [0], {}
    word = lambda p: code[p] << 8 | code[p + 1]
    while todo:
        p = todo.pop()
        while p not in seen:
            at, o = p, code[p]; p += 1
            if o & 0x80: n = 3
            elif o & 0x40: n = 2 + (1 if o & 0x30 else 2) + (1 if o & 0x0c else 2) + (o & 3 in (1, 2))
            elif o in (4, 7): n = 2; todo.append(word(p))
            elif o in (8, 9): n = 3; todo.append(word(p + 1))
            elif o == 10: n = 5 + (code[p] & 0xC0 == 0x40); todo.append(word(p + n - 2))
            else: n = SIZE[o]
            seen[at] = (o, code[p:p + n], p + n); p += n
            if o in (5, 0x11): break
            if o == 7: break
    return seen


class Shapes:
    """The shapes of a part. A number for each: where it is, in units of 4 bytes.

    A shape is a count, then for each polygon where it is, its colour and its place. One not seen before is right there: its `where` is 0."""
    def __init__(self, base): self.data = bytearray(); self.base = base; self.made = {}; self.done = {}; self.lists = {}; self.polygons = 0

    def put(self, items):
        """Nothing goes over the end of a block."""
        def lay(start):
            out, new = bytearray(struct.pack(">H", len(items))), {}
            for p, c, x, y in items:
                at = self.made.get(p, new.get(p, 0)); assert at < 1 << 19
                out += struct.pack(">HBhh", at & 0xFFFF, min(c, 17) | at >> 16 << 5, x, y)
                if not at: new[p] = start + len(out); out += p
            return out, new
        self.data += bytes(-len(self.data) % 4)
        out, new = lay(self.base + len(self.data))
        if len(self.data) % BLOCK + len(out) > BLOCK:
            self.data += bytes(-len(self.data) % BLOCK); out, new = lay(self.base + len(self.data))
        assert len(out) <= BLOCK, len(out)
        n = (self.base + len(self.data)) // 4; assert n < 65536
        self.data += out; self.made.update(new); self.polygons += len(new)
        return n

    def polygon(self, d, at, exact):
        w, h, n = d[at + 1:at + 4]
        if n < 4 or n > 50 or n & 1: return None
        c = d[at + 4:at + 4 + 2 * n]; half = n // 2
        rows = [(c[2 * i + 1], c[2 * (n - 1 - i)], c[2 * i]) for i in range(half)] # y, left, right
        keep = [0]
        while keep[-1] < half - 1:
            i = keep[-1]; best = i + 1
            for j in range(i + 2, half):
                (y0, l0, r0), (y1, l1, r1) = rows[i], rows[j]
                far = 0
                for y, l, r in rows[i + 1:j]:
                    if y1 <= y0 or not y0 <= y <= y1: far = 99; break
                    t = (y - y0) / (y1 - y0); far = max(far, abs(l0 + (l1 - l0) * t - l), abs(r0 + (r1 - r0) * t - r))
                if far > (0.01 if exact else 0.7): break
                best = j
            keep.append(best)
        return bytes([w, h, len(keep)] + [v for i in keep for v in rows[i]])

    def flat(self, d, at, colour, x, y, out, exact):
        k = d[at]
        if k >= 0xC0:
            p = self.polygon(d, at, exact)
            if p is not None: out.append((p, k & 0x3F if colour & 0x80 else colour, x, y))
        elif k & 0x3F == 2:
            x -= d[at + 1]; y -= d[at + 2]; p = at + 4
            for _ in range(d[at + 3] + 1):
                to = d[p] << 8 | d[p + 1]; cx, cy = x + d[p + 2], y + d[p + 3]; p += 4; c = 0xFF
                if to & 0x8000: c = d[p] & 0x7F; p += 2
                self.flat(d, to << 1 & 0xFFFF, c, cx, cy, out, exact)

    def shape(self, bank, d, at, zoomed):
        if (bank, at, zoomed) not in self.done:
            out = []; self.flat(d, at, 0xFF, 0, 0, out, zoomed)
            key = tuple(out)
            if key not in self.lists: self.lists[key] = self.put(out)
            self.done[bank, at, zoomed] = self.lists[key]
        return self.done[bank, at, zoomed]


def script(res, part, effects):
    """The part's script in our own layout, and its shapes."""
    code, own, others = res[part[1]], res[part[2]], res[G.actors(res, part)]
    seen = read(code)
    order = sorted(seen)
    def length(o):
        if o & 0x80 or o & 0x40 and simple(o): return 6
        return 9 if o & 0x40 else LENGTH[o]
    hop = None; where, at, goes = {}, 1, {} # goes: a jump put in where the next instruction isn't the one behind it
    for i, p in enumerate(order):
        o, a, after = seen[p]
        if at <= HALF - 16 < at + 16 and at + length(o) + 6 > HALF - 16: hop, at = p, HALF + 1 # a string ends here: jump into the next
        where[p] = at
        at += length(o)
        if o not in (5, 7, 0x11) and (i + 1 == len(order) or order[i + 1] != after): goes[p] = after; at += 3
    assert at < 65536
    shapes = Shapes((at + BLOCK - 1) // BLOCK * BLOCK)
    out = bytearray(); H = lambda v: [v >> 8 & 255, v & 255]
    W = lambda a, i: a[i] << 8 | a[i + 1]
    for p in order:
        o, a, after = seen[p]
        if p == hop: out += bytes([7, *H(HALF + 1)]); out += bytes(HALF - len(out))
        assert len(out) + 1 == where[p]
        if o & 0x80:
            x, y = a[1], a[2]
            if y > 199: x += y - 199; y = 199
            out += bytes([27, *H(shapes.shape(0, own, (o << 8 | a[0]) << 1 & 0xFFFF, False)), *H(x), y])
        elif o & 0x40:
            i = 2; xv = yv = 0; k = o & 3
            if not o & 0x20 and not o & 0x10: x = s16(W(a, i)); i += 2
            elif not o & 0x20: x = a[i]; xv = 1; i += 1
            else: x = a[i] + (256 if o & 0x10 else 0); i += 1
            if not o & 8 and not o & 4: y = s16(W(a, i)); i += 2
            elif not o & 8: y = a[i]; yv = 1; i += 1
            else: y = a[i]; i += 1
            n = shapes.shape(int(k == 3), others if k == 3 else own, W(a, 0) << 1 & 0xFFFF, k in (1, 2))
            if simple(o): out += bytes([28, *H(n), x, y, 0]) # both from variables, which is how most that move are drawn
            else: out += bytes([29, *H(n), *H(x), *H(y), xv | yv << 1 | (k if k < 3 else 0) << 2, a[i] if k in (1, 2) else 0])
        elif o in (4, 7): out += bytes([o, *H(where[W(a, 0)])])
        elif o in (8, 9): out += bytes([o, a[0], *H(where[W(a, 1)])])
        elif o == 10:
            how = a[0]; kind = how & 7; assert kind < 6
            v = [a[2], 0] if how & 0x80 else [a[2], a[3]] if how & 0x40 else [0, a[2]]
            out += bytes([30 + kind + (6 if how & 0x80 else 0), a[1], *v, *H(where[W(a, len(a) - 2)])])
        elif o == 11: out += bytes([11, a[0]])
        elif o == 14: out += bytes([14, a[0], (a[1] & 15) * 17])
        elif o in (22, 23): out += bytes([o, a[0], W(a, 1) & 15])
        elif o == 24: out += bytes([24, effects.get((W(a, 0), a[2], min(a[3], 63)), 255) if a[3] else 255, a[4] & 3])
        elif o in (18, 26): pass
        else: out += bytes([o, *a])
        if p in goes: out += bytes([7, *H(where[goes[p]])])
    assert len(out) + 1 == at
    return bytes(out), shapes


def simple(o): return o & 0x3F in (0x14, 0x17) # x and y from variables, at its own size


def cartridge(data, code="", effects=b""):
    """The text form of a cartridge."""
    data = data.ljust(CART, b"\0")
    out = ["pico-8 cartridge // http://www.pico-8.com", "version 42", "__lua__", code.rstrip("\n")] if code else ["pico-8 cartridge // http://www.pico-8.com", "version 42"]
    def section(name, lines):
        while lines and not lines[-1].strip("0"): lines.pop()
        if lines: out.append(f"__{name}__"); out.extend(lines)
    section("gfx", ["".join(f"{b & 15:x}{b >> 4:x}" for b in data[i:i + 64]) for i in range(0, 0x2000, 64)])
    section("gff", [data[i:i + 128].hex() for i in range(0x3000, 0x3100, 128)])
    section("map", [data[i:i + 128].hex() for i in range(0x2000, 0x3000, 128)])
    lines = []
    for i in range(0x3100, CART, 68):
        s = data[i:i + 68]; notes = struct.unpack("<32H", s[:64])
        lines.append(s[64:].hex() + "".join(f"{n & 63:02x}{(n >> 6 & 7) | (n >> 15) << 3:x}{n >> 9 & 7:x}{n >> 12 & 7:x}" for n in notes))
    section("sfx", lines)
    return "\n".join(out) + "\n"


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    res = G.resources(); stream, starts = bytearray(), []
    for part in G.PARTS[1:]:
        code = res[part[1]]
        uses = sorted({(a[0] << 8 | a[1], a[2], min(a[3], 63)) for o, a, _ in read(code).values() if o == 24 and a[3]})
        slots, effects = sounds.effects(res, uses)
        text, shapes = script(res, part, slots)
        head = colours.palettes(res[part[0]][:1024]) + effects
        raw = head.ljust(BLOCK, b"\0")
        text = text.ljust((len(text) + BLOCK - 1) // BLOCK * BLOCK, b"\0")
        blocks = text + bytes(shapes.data)
        z = zlib.compressobj(9, zlib.DEFLATED, -13, 9); packed = z.compress(raw + blocks) + z.flush()
        starts.append((len(stream), (len(text)) // BLOCK)); stream += packed
        print(f"part {len(starts)}: script {len(text)}, {shapes.polygons} polygons, {len(shapes.data)} bytes of shapes, {len(slots)} sounds; {len(packed)} packed")
    stream += bytes(16) # the reader looks a little ahead
    carts = [bytes(stream[i:i + CART]) for i in range(0, len(stream), CART)]
    print(f"{len(carts)} cartridges of data")
    assert len(carts) <= 31, "more than PICO-8 bundles into one program"
    for i, c in enumerate(carts): (OUT / f"fissure{i + 1}.p8").write_text(cartridge(c))
    lua = (HERE / "main.lua").read_text()
    table = "parts={" + ",".join(f"{{{a // CART + 1},{a % CART},{n}}}" for a, n in starts) + "}"
    if len(sys.argv) > 3: # how many ticks, and which keys
        table += '\nreplay="' + ",".join(f"{len(list(g))},{k}" for k, g in itertools.groupby(b & 31 for b in Path(sys.argv[3]).read_bytes()[1::2])) + '"'
        (OUT / "palettes.bin").write_bytes(b"".join(res[p[0]][:1024] for p in G.PARTS[1:])) # to see the pictures in the game's own colours
    else: lua = re.sub(r"--TEST\[.*?--TEST\]\n|[^\n]*--TEST\n", "", lua, flags=re.S)
    (OUT / "fissure.p8").write_text(cartridge(b"", lua.replace("--DATA--", table)) + label())


def label():
    """The picture on the cartridge."""
    from PIL import Image
    a = np.asarray(Image.open(G.ROOT / "chgame/cover.png").convert("RGB").resize((128, 128), Image.LANCZOS))
    near = ((colours.lab(a.reshape(-1, 3))[:, None] * colours.HUE - colours.THEIRS[None]) ** 2).sum(2).argmin(1).reshape(128, 128)
    return "__label__\n" + "\n".join("".join("0123456789abcdefghijklmnopqrstuv"[c] for c in row) for row in near) + "\n"


if __name__ == "__main__": main()
