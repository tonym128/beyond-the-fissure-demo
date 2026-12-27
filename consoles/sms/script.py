"""The game's scripts as Z80 programs, in banks of 16 KB for slot 1. Its variables are 256 words from VARS on.

Where a bank ends the program goes on in the next one. What leads into another bank goes over a stub at the end of its own:
call far_jump or far_call, .dw address, .db bank.
"""
import struct
import bake

VARS = 0xC000


def instructions(code):
    """[(at, operation, operands, what comes next runs into the one behind it?)] for all that can be reached, in the order of the script."""
    word = bake.word; todo, out = [0], {}
    while todo:
        p = todo.pop()
        while p not in out:
            at = p; o = code[p]; p += 1; on = True; v = []
            if o & 0x80:
                x, y = code[p + 1], code[p + 2]; p += 3
                if y > 199: x += y - 199; y = 199
                v = [at, ("i", x), ("i", y), ("i", 64)]; o = 0x80
            elif o & 0x40:
                p += 2
                if o & 0x20: x = "i", code[p] + (256 if o & 0x10 else 0); p += 1
                elif o & 0x10: x = "v", code[p]; p += 1
                else: x = "i", word(code, p); p += 2
                if o & 8: y = "i", code[p]; p += 1
                elif o & 4: y = "v", code[p]; p += 1
                else: y = "i", word(code, p); p += 2
                z = "i", 64
                if o & 3 in (1, 2): z = ("v" if o & 3 == 1 else "i"), code[p]; p += 1
                v = [at + 1, x, y, z]; o = 0x80
            elif o in (0, 3, 0x14, 0x15, 0x16, 0x17): v = [code[p], word(code, p + 1)]; p += 3
            elif o in (1, 2, 0x13): v = [code[p], code[p + 1]]; p += 2
            elif o in (4, 7): v = [word(code, p)]; p += 2; todo.append(v[0]); on = o == 4
            elif o in (8, 9): v = [code[p], word(code, p + 1)]; p += 3; todo.append(v[1])
            elif o == 0xa:
                how, b, a = code[p], code[p + 1], code[p + 2]; p += 3; kind = "v" if how & 0x80 else "i"
                if how & 0xC0 == 0x40: a = a << 8 | code[p]; p += 1
                v = [how & 7, b, (kind, a), word(code, p)]; p += 2; todo.append(v[3])
            elif o in (5, 0x11): on = False
            else: v = list(code[p:p + bake.SIZE[o]]); p += bake.SIZE[o]
            out[at] = o, v, p if on else None
            if not on: break
    return [(at, *out[at]) for at in sorted(out)]


def translate(code, engine, shape):
    """engine: {name: address}; shape(where, moves?): ("put" or "move" or "zoom", bank, address). Gives a function that puts the program into a Cartridge, and
    returns where it begins."""
    lo = lambda v: v & 255; w = lambda v: struct.pack("<H", v & 0xFFFF); var = lambda n: w(VARS + 2 * n)
    listing = instructions(code); pieces = [] # (at, bytes, [(place, kind, to)]): kind "to": an address here, "task": a bank and an address
    for i, (at, o, v, after) in enumerate(listing):
        b, fix = bytearray(), []
        call = lambda n: b"\xCD" + w(engine[n])
        def jump(op, to): b.append(op); fix.append((len(b), "call" if op == 0xCD else "jump", to)); b.extend(b"\0\0")
        def hl(x): return b"\x2A" + var(x[1]) if x[0] == "v" else b"\x21" + w(x[1])
        def de(x): return b"\xED\x5B" + var(x[1]) if x[0] == "v" else b"\x11" + w(x[1])
        save = lambda n: b"\x22" + var(n)
        if o == 0x80:
            where, x, y, z = v; how, bank, record = shape(where)
            if how == "put": b += b"\x3E" + bytes([bank]) + b"\x21" + w(record) + call("put")
            elif how != "none":
                if how == "zoom": b += hl(z) + b"\x22" + w(engine["_zoom_now"])
                b += hl(x) + de(y) + b"\x3E" + bytes([bank]) + b"\x01" + w(record) + call(how)
        elif o == 0: b += b"\x21" + w(v[1]) + save(v[0])
        elif o == 1: b += hl(("v", v[1])) + save(v[0])
        elif o == 2: b += hl(("v", v[0])) + de(("v", v[1])) + b"\x19" + save(v[0])
        elif o == 3:
            n = v[1] & 0xFFFF
            b += hl(("v", v[0])) + (b"\x23" * n if n < 4 else b"\x2B" * (65536 - n) if n > 65532 else b"\x11" + w(n) + b"\x19") + save(v[0])
        elif o == 0x13: b += hl(("v", v[0])) + de(("v", v[1])) + b"\xB7\xED\x52" + save(v[0])
        elif o in (0x14, 0x15):
            b += hl(("v", v[0]))
            for load, store, n in ((0x7D, 0x6F, v[1] & 255), (0x7C, 0x67, v[1] >> 8)): b += bytes([load, 0xE6 if o == 0x14 else 0xF6, n, store])
            b += save(v[0])
        elif o == 0x16: b += hl(("v", v[0])) + b"\x29" * (v[1] & 15) + save(v[0])
        elif o == 0x17: b += hl(("v", v[0])) + b"\xCB\x3C\xCB\x1D" * (v[1] & 15) + save(v[0])
        elif o == 4: jump(0xCD, v[0])
        elif o == 5: b += b"\xC9"
        elif o == 6: b += call("pause")
        elif o == 7: jump(0xC3, v[0])
        elif o == 0x11: b += b"\xC3" + w(engine["end"])
        elif o == 8:
            n = v[0] & 63; b += b"\x21"; fix.append((len(b), "task", v[1])); b += b"\0\0\x3E\0\x22" + w(engine["_next_at"] + 2 * n) + b"\x32" + w(engine["_next_bank"] + n)
        elif o == 9: b += hl(("v", v[0])) + b"\x2B" + save(v[0]) + b"\x7C\xB5"; jump(0xC2, v[1])
        elif o == 0xa:
            how, x, y, to = v
            if how < 2:
                if y == ("i", 0): b += hl(("v", x)) + b"\x7C\xB5"
                elif y[0] == "i": b += hl(("v", x)) + b"\x11" + w(-y[1]) + b"\x19\x7C\xB5"
                else: b += hl(("v", x)) + de(y) + b"\xB7\xED\x52"
                jump(0xCA if how == 0 else 0xC2, to)
            elif how < 6: # below: carry after "less" (hl < de, with their signs)
                first, second = (y, ("v", x)) if how in (2, 5) else (("v", x), y)
                b += hl(first) + de(second) + call("less"); jump(0xDA if how in (2, 4) else 0xD2, to)
        elif o == 0xb: b += b"\x3E" + bytes([v[0]]) + b"\x32" + w(engine["_next_palette"])
        elif o == 0xc: b += b"\x21" + bytes([v[0], v[1] & 63]) + b"\x3E" + bytes([v[2]]) + call("tasks")
        elif o == 0xd: b += b"\x3E" + bytes([v[0]]) + call("page")
        elif o == 0xe: b += b"\x21" + bytes([v[0], v[1] & 15]) + call("fill")
        elif o == 0xf: b += b"\x21" + bytes(v) + call("copy")
        elif o == 0x10: b += b"\x3E" + bytes([v[0]]) + call("show")
        elif o == 0x18:
            sound = shape(("sound", bake.word(bytes(v), 0), v[2])); b += b"\x21" + w(sound) + b"\x11" + bytes([v[4] & 3, v[3]]) + call("play")
        elif o == 0x19: b += b"\x21" + w(v[0] << 8 | v[1]) + call("load")
        elif o not in (0x12, 0x1a): raise SystemExit(f"operation {o:x}")
        if after is not None and (i + 1 == len(listing) or listing[i + 1][0] != after): jump(0xC3, after)
        pieces.append((at, bytes(b), fix))

    def put(cart):
        # as many as a bank holds together with its stubs, then the next
        groups, now, size, stubs = [], [], 0, set()
        for piece in pieces:
            more = {(k, to) for _, k, to in piece[2] if k != "task"}
            if now and size + len(piece[1]) + 6 * len(stubs | more) + 12 > 0x4000: groups.append(now); now, size, stubs = [], 0, set()
            now.append(piece); size += len(piece[1]); stubs |= more
        groups.append(now); first = len(cart.banks); where = {}
        assert first + len(groups) <= 255, "too large for the cartridge" # 255 stands for a task that ends
        for n, g in enumerate(groups):
            at = 0x4000
            for piece in g: where[piece[0]] = first + n, at; at += len(piece[1])
        for n, g in enumerate(groups):
            out, late, stub = bytearray(), [], {}
            for at, b, fix in g:
                for place, kind, to in fix: late.append((len(out) + place, kind, to))
                out += b
            if n + 1 < len(groups): out += b"\xC3"; late.append((len(out), "jump", groups[n + 1][0][0])); out += b"\0\0"
            for place, kind, to in late:
                bank, address = where[to]
                if kind == "task": out[place + 3] = bank
                elif bank != first + n or kind == "call": # a routine may go on into the next bank and return from there
                    if (kind, to) not in stub:
                        stub[kind, to] = 0x4000 + len(out); out += b"\xCD" + w(engine["far_call" if kind == "call" else "far_jump"]) + w(address) + bytes([bank])
                    address = stub[kind, to]
                out[place:place + 2] = w(address)
            assert len(out) <= 0x4000; cart.banks.append(out)
            if len(out) < 0x3800: cart.open.append(first + n)
        return where[0]
    return put
