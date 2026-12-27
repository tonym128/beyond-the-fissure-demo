"""The scripts for the plain cartridge, as script.s reads them.

Every instruction begins with a word, its number * 2; places of variables are doubled, numbers are words, and where to go
to is an address. The instructions that are most of what a script does have a form for each kind of operand. What draws
has the address of the shape's record (ready.py). The others keep their own bytes.
"""
import struct
import bake

FAST = ["seti", "setv", "addi", "addv", "subv", "andi", "ori", "shl", "shr", "call", "ret", "pause", "end", "goto", "loop",
        "eqi", "eqv", "nei", "nev", "gei", "gev", "lti", "ltv"] + [f"draw{x}{y}{z}" for x in "iv" for y in "iv" for z in "iv"] + ["seek"]
RAW = 0x1B # the numbers up to here are the game's own
NUM = {n: RAW + i for i, n in enumerate(FAST)}


def translate(code, records):
    """records: {where a shape's number is: (its record's address, or its known places'; are they?)}. Gives make(base), for the script at address `base` of its bank."""
    word = bake.word; todo, seen, out = [0], set(), {} # out: at: (name, operands). An operand ("to", x) is a place in the script
    while todo:
        p = todo.pop()
        while p not in seen:
            seen.add(p); start = p; o = code[p]; p += 1; to = None
            def put(name, *operands): out[start] = (name, operands)
            def draw(where, x, y, z):
                record, known = records[where]; kinds = x[0] + y[0] + z[0]
                put("seek" if known else "draw" + kinds, ("rec", record), x[1], y[1], z[1], *([sum(2 ** i for i in range(3) if kinds[i] == "v")] if kinds != "iii" else []))
            if o & 0x80:
                x, y = code[p + 1], code[p + 2]; p += 3
                if y > 199: x += y - 199; y = 199
                draw(start, ("i", x), ("i", y), ("i", 64))
            elif o & 0x40:
                p += 2
                if o & 0x20: x = "i", code[p] + (256 if o & 0x10 else 0); p += 1
                elif o & 0x10: x = "v", code[p] * 2; p += 1
                else: x = "i", word(code, p); p += 2
                if o & 8: y = "i", code[p]; p += 1
                elif o & 4: y = "v", code[p] * 2; p += 1
                else: y = "i", word(code, p); p += 2
                z = "i", 64
                if o & 3 in (1, 2): z = ("v", code[p] * 2) if o & 3 == 1 else ("i", code[p]); p += 1
                draw(start + 1, x, y, z)
            elif o in (0, 3, 0x14, 0x15): put({0: "seti", 3: "addi", 0x14: "andi", 0x15: "ori"}[o], code[p] * 2, word(code, p + 1)); p += 3
            elif o in (0x16, 0x17): put("shl" if o == 0x16 else "shr", code[p] * 2, word(code, p + 1) & 15); p += 3
            elif o in (1, 2, 0x13): put({1: "setv", 2: "addv", 0x13: "subv"}[o], code[p] * 2, code[p + 1] * 2); p += 2
            elif o == 4: to = word(code, p); put("call", ("to", to)); p += 2
            elif o == 5: put("ret"); break
            elif o == 6: put("pause")
            elif o == 7: todo.append(word(code, p)); put("goto", ("to", todo[-1])); break
            elif o == 8: to = word(code, p + 1); put(8, code[p:p + 1], ("TO", to)); p += 3
            elif o == 9: to = word(code, p + 1); put("loop", code[p] * 2, ("to", to)); p += 3
            elif o == 0xa:
                how, b, a = code[p], code[p + 1] * 2, code[p + 2]; p += 3; kind = "i"
                if how & 0x80: kind = "v"; a *= 2
                elif how & 0x40: a = a << 8 | code[p]; p += 1
                to = word(code, p); p += 2; how &= 7
                if how >= 6: to = None; put(None)
                elif how < 2: put(("eq", "ne")[how] + kind, b, a, ("to", to))
                elif kind == "v": # above is below, the other way round
                    if how in (2, 5): a, b = b, a
                    put(("lt", "ge", "lt", "ge")[how - 2] + "v", b, a, ("to", to))
                else:
                    if how in (2, 5):
                        assert a != 0x7FFF; a = a + 1 & 0xFFFF
                    put(("ge", "ge", "lt", "lt")[how - 2] + "i", b, a, ("to", to))
            elif o == 0x11: put("end"); break
            elif o in (0x12, 0x1a): put(None); p += 5
            else: put(o, code[p:p + bake.SIZE[o]]); p += bake.SIZE[o]
            if to is not None: todo.append(to)

    size = lambda x: {"rec": 4, "to": 2, "TO": 2}[x[0]] if isinstance(x, tuple) else len(x) if isinstance(x, bytes) else 2
    places, n = {}, 0
    for at in sorted(out):
        places[at] = n; name, operands = out[at]
        if name is not None: n += 2 + sum(size(x) for x in operands)

    def make(base):
        r = bytearray()
        for at in sorted(out):
            name, operands = out[at]
            if name is None: continue
            r += struct.pack("<H", 2 * (NUM[name] if isinstance(name, str) else name))
            for x in operands:
                if isinstance(x, bytes): r += x
                elif not isinstance(x, tuple): r += struct.pack("<H", x & 0xFFFF)
                elif x[0] == "rec": r += struct.pack("<I", x[1])
                else: r += struct.pack("<H" if x[0] == "to" else ">H", base + places[x[1]] & 0xFFFF)
        assert places[0] == 0
        return bytes(r)
    return make

