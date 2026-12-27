"""From 16 colours to 4: programs for the Game Boy Color that make its tiles from the picture's, one for each set of 4 colours.

The picture has 4 planes, 4 bytes a line; a tile of the console 2. Which of a set's colours stands for one of ours is a function of 4 bits, and so
it can be worked out for 8 pixels at once with and, or, xor. The shortest way for every such function is looked up in a table made here.

A program begins with SP at the tile in the picture and DE where the new one goes, interrupts off, and ends in the engine: at `fits`, or as
soon as a line has a pixel that the set has no good colour for, at `fails`.
"""
import itertools, pickle
from functools import lru_cache
from pathlib import Path
import numpy as np

VARIABLE = [sum(1 << i for i in range(16) if i >> p & 1) for p in range(4)]     # a plane as a function: which of the 16 colours have it
REG = [1, 0, 3, 2]                                                              # planes 0 to 3 after pop bc, pop de: c, b, e, d
AND, OR, XOR = 0xA0, 0xB0, 0xA8
CACHE = Path(__file__).resolve().parents[2] / ".dev/gbc/ways.pickle"
ALL = 0xFFFF


def make_ways():
    """[code for each of the 65536 functions]: it leaves the value in A; (HL) is free for something in between."""
    cost = np.full(65536, 99, np.int16); how = [None] * 65536; layers = {1: []}
    def found(f, c, code):
        if c < cost[f]: cost[f] = c; how[f] = code; layers.setdefault(c, []).append(f)
    for p in range(4): found(VARIABLE[p], 1, bytes([0x78 + REG[p]]))
    found(0, 1, b"\xAF"); found(ALL, 2, b"\x3E\xFF")
    def chains(c):
        for f in [f for f in layers.get(c, []) if cost[f] == c]:
            for p in range(4):
                for op, g in ((AND, f & VARIABLE[p]), (OR, f | VARIABLE[p]), (XOR, f ^ VARIABLE[p])): found(g, c + 1, how[f] + bytes([op + REG[p]]))
            found(f ^ ALL, c + 1, how[f] + b"\x2F")
    for c in range(1, 8): chains(c)
    plain = [(int(cost[f]), f) for f in range(65536) if cost[f] <= 7]; pure = {f: how[f] for _, f in plain}; by = {}
    for c, f in plain: by.setdefault(c, []).append(f)
    for total in range(3, 26):
        chains(total)                                                           # on from what was put together
        if (cost < 99).all() and total > cost.max(): break
        for a in range(1, total - 4):                                           # g, kept in (HL); then h; then both together
            hs = by.get(total - 4 - a, []) if total - 4 - a <= 7 else []; gs = [g for g in layers.get(a, []) if cost[g] == a]
            if not hs or not gs: continue
            H = np.array(hs, np.uint16)
            for g in gs:
                for op, r in ((0xA6, H & g), (0xB6, H | g), (0xAE, H ^ g)):
                    for k in np.nonzero(cost[r] > total)[0]:
                        f = int(r[k])
                        if cost[f] > total: found(f, total, how[g] + b"\x77" + pure[hs[k]] + bytes([op]))
    return cost.tolist(), how


@lru_cache(None)
def ways():
    if CACHE.exists(): return pickle.loads(CACHE.read_bytes())
    w = make_ways(); CACHE.parent.mkdir(parents=True, exist_ok=True); CACHE.write_bytes(pickle.dumps(w)); return w


def programs(near, misses, worse, fits, fails):
    """(which of our colours the set's four numbers stand for, program that checks, program that does not, program that is content with less).
    near: for each of the 16 colours which of the 4 is nearest; misses: the colours that none of them will do for; worse: those that are far off."""
    cost, how = ways(); best = None
    for order in itertools.permutations(range(4)):                              # any number can be any colour: the one with the shortest programs
        f = [sum(1 << c for c in range(16) if order[near[c]] >> p & 1) for p in range(2)]
        if best is None or cost[f[0]] + cost[f[1]] < best[0]: best = cost[f[0]] + cost[f[1]], order, f
    _, order, f = best; pops = b"\xC1\xD1"; line = how[f[0]] + b"\x22" + how[f[1]] + b"\x22"; end = b"\xC3" + fits.to_bytes(2, "little")
    def program(misses):
        miss = sum(1 << c for c in misses); check = how[miss] if miss else b""
        if miss: check += (b"\xB7" if check[-1] == 0x2F or check[-1] & 0xC0 == 0x40 else b"") + b"\xC2" + fails.to_bytes(2, "little")
        return b"\x62\x6B" + (pops + check + line) * 8 + end                    # hl = de first
    return order, program(misses), program([]), program(worse)


def value(code, colour):
    """For the test: what a piece of code gives for one colour."""
    r = {0: colour >> 1 & 1, 1: colour & 1, 2: colour >> 3 & 1, 3: colour >> 2 & 1, 6: 0}; a = 0; i = 0
    while i < len(code):
        o = code[i]; i += 1
        if o == 0x3E: a = code[i] & 1; i += 1
        elif o == 0x77: r[6] = a
        elif o == 0x2F: a ^= 1
        elif o & 0xF8 == 0x78: a = r[o & 7]
        elif o == 0xAF: a = 0
        elif o & 0xF8 == AND: a &= r[o & 7]
        elif o & 0xF8 == OR: a |= r[o & 7]
        elif o & 0xF8 == XOR: a ^= r[o & 7]
        else: raise ValueError(hex(o))
    return a


if __name__ == "__main__":
    cost, how = ways()
    wrong = sum(any(value(how[f], c) != f >> c & 1 for c in range(16)) for f in range(0, 65536, 7))
    print("functions wrong:", wrong, "; cycles on average", sum(cost) / 65536, "at most", max(cost), "; longest", max(map(len, how)), "bytes")
