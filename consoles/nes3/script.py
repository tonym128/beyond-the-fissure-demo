"""The game's scripts as 6502 programs, in banks of 8 KB for $A000. Its variables are 256 low bytes at LOW and as many high ones at HIGH.

Where a bank ends the program goes on in the next one. What leads into another bank goes over a stub at the end of its own:
jsr far_jump or far_call, .addr address, .byte bank.
"""
import struct
import bake
from cartridge import BANK

# in this version what is common has its numbers behind the call: shorter, if slower
LOW, HIGH, BASE = 0x200, 0x300, 0xA000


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
    """engine: {name: address}; shape(where): ("put" or "move" or "zoom", bank, address). Gives a function that puts the program into a Cartridge,
    and returns where it begins. What is common and long is done by routines of the engine, with what they need behind the call."""
    w = lambda v: struct.pack("<H", v & 0xFFFF); at = lambda name, more=0: w(engine[name] + more)
    lda = lambda x, half: b"\xAD" + w((HIGH if half else LOW) + x[1]) if x[0] == "v" else bytes([0xA9, x[1] >> 8 * half & 255])
    op = lambda byte, x, half: bytes([byte | 0x0C]) + w((HIGH if half else LOW) + x[1]) if x[0] == "v" else bytes([byte | 8, x[1] >> 8 * half & 255]) # adc 61, sbc E1, cmp C1, eor 41, ora 01
    listing = instructions(code); pieces = []
    for i, (here, o, v, after) in enumerate(listing):
        b, fix = bytearray(), []        # fix: (place, kind, where to); the kind of a branch is its operation, and it is the last thing
        call = lambda n: b"\x20" + at(n)
        def jump(op_, to): b.append(op_); fix.append((len(b), "call" if op_ == 0x20 else "jump", to)); b.extend(b"\0\0")
        def branch(op_, to): fix.append((len(b), op_, to))
        ldx, ldy, lda_ = (lambda n: bytes([0xA2, n])), (lambda n: bytes([0xA0, n])), (lambda n: bytes([0xA9, n]))
        if o == 0x80:
            where, x, y, z = v; how, bank, record = shape(where)
            if how in ("put", "put all"): b += call("put_at" if how == "put" else "put_all") + bytes([bank]) + record
            elif how != "none":
                if how == "zoom": b += ldx(z[1]) + call("zoom_var") if z[0] == "v" else lda(z, 0) + ldx(z[1] >> 8 & 255) + call("zoom_is")
                given = lambda q: bytes([q[1]]) if q[0] == "v" else w(q[1])
                b += call("draw_" + x[0] + y[0]) + given(x) + given(y) + bytes([bank]) + record
        elif o == 0:
            n = v[1] & 0xFFFF; b += call("in_0") + bytes([v[0]]) if n == 0 else call("in_byte") + bytes([v[0], n]) if n < 256 else ldx(v[0]) + ( lda_(n & 255) + ldy(n >> 8) + call("set_word"))
        elif o == 1: b += call("in_var") + bytes(v[:2])
        elif o == 3:
            n = v[1] & 0xFFFF; b += call("in_add") + bytes([v[0], n]) if 1 < n < 256 else ldx(v[0]) + (call("add_1") if n == 1 else call("sub_1") if n == 65535 else lda_(n) + call("add_byte") if n < 256 else lda_(n & 255) + call("sub_byte") if n >= 0xFF00 else lda_(n & 255) + ldy(n >> 8) + call("add_word"))
        elif o in (2, 0x13): b += ldx(v[0]) + ldy(v[1]) + call("add_var" if o == 2 else "sub_var")
        elif o == 0x14 and v[1] < 256: b += ldx(v[0]) + lda_(v[1]) + call("and_byte")
        elif o in (0x14, 0x15): b += ldx(v[0]) + lda_(v[1] & 255) + ldy(v[1] >> 8 & 255) + call("and_word" if o == 0x14 else "or_word")
        elif o in (0x16, 0x17):
            if v[1] & 15: b += ldx(v[0]) + ldy(v[1] & 15) + call("shift_left" if o == 0x16 else "shift_right")
        elif o == 4: jump(0x20, v[0])
        elif o == 5: b += b"\x60"
        elif o == 6: b += call("pause")
        elif o == 7: jump(0x4C, v[0])
        elif o == 0x11: b += b"\x4C" + at("end")
        elif o == 8: b += ldx(v[0] & 63) + call("task_at"); fix.append((len(b), "task", v[1])); b += b"\0\0\0"
        elif o == 9: b += ldx(v[0]) + call("down"); branch(0xD0, v[1])
        elif o == 0xa:
            how, x, y, to = v; x = ("v", x)
            if how < 2:
                if y == ("i", 0): b += call("if_0") + bytes([x[1]])
                elif y[0] == "i" and 0 <= y[1] < 256: b += call("if_is") + bytes([x[1], y[1]])
                else: b += lda(x, 0) + op(0x41, y, 0) + bytes([0x85, engine["t0"]]) + lda(x, 1) + op(0x41, y, 1) + bytes([0x05, engine["t0"]])
                branch(0xD0 if how else 0xF0, to)
            elif how < 6: # with their signs: N after first - second, corrected for overflow
                first, second = (y, x) if how in (2, 5) else (x, y)
                if y == ("i", 0) and how in (3, 4): b += lda(x, 1); branch(0x10 if how == 3 else 0x30, to) # the sign says it
                elif y[0] == "i" and 0 <= y[1] < 256: b += call("if_over" if how in (2, 5) else "if_less") + bytes([x[1], y[1]]); branch(0x30 if how in (2, 4) else 0x10, to)
                else: b += lda(first, 0) + op(0xC1, second, 0) + lda(first, 1) + op(0xE1, second, 1) + b"\x50\x02\x49\x80"; branch(0x30 if how in (2, 4) else 0x10, to)
        elif o == 0xb: b += lda_(v[0]) + b"\x8D" + at("next_palette")
        elif o == 0xc: b += bytes([0xA2, v[0], 0xA0, v[1] & 63, 0xA9, v[2]]) + call("tasks")
        elif o == 0xd: b += lda_(v[0]) + call("page")
        elif o == 0xe: b += lda_(v[0]) + ldx(v[1] & 15) + call("fill")
        elif o == 0xf: b += lda_(v[0]) + ldx(v[1]) + call("copy")
        elif o == 0x10: b += lda_(v[0]) + call("show")
        elif o == 0x18:
            sound = shape(("sound", bake.word(bytes(v), 0), v[2])); b += lda_(sound) + ldx(v[4] & 3) + ldy(v[3]) + call("play")
        elif o == 0x19: b += lda_(v[1]) + ldx(v[0]) + call("load")
        elif o not in (0x12, 0x1a): raise SystemExit(f"operation {o:x}")
        extra = after is not None and (i + 1 == len(listing) or listing[i + 1][0] != after)
        if extra and fix and isinstance(fix[-1][1], int): pieces.append((here, bytes(b), fix)); b, fix = bytearray(), []; here = None
        if extra: jump(0x4C, after)
        pieces.append((here, bytes(b), fix))

    def sizes(g, far):
        """How long each piece is, with branches that reach their aim where they can; far: those that cannot."""
        inside = {p[0] for p in g}
        for n, p in enumerate(g):
            if p[2] and isinstance(p[2][-1][1], int) and p[2][-1][2] not in inside: far.add(n)
        while True:
            to, where, size = 0, {}, []
            for n, p in enumerate(g):
                if p[0] is not None: where[p[0]] = to
                size.append(len(p[1]) + ((5 if n in far else 2) if p[2] and isinstance(p[2][-1][1], int) else 0)); to += size[-1]
            to, more = 0, set()
            for n, p in enumerate(g):
                to += size[n]
                if p[2] and isinstance(p[2][-1][1], int) and n not in far and not -128 <= where[p[2][-1][2]] - to <= 127: more.add(n)
            if not more: return size
            far |= more

    def put(cart):
        rough = sizes(pieces, set()); groups, now, size, stubs, here = [], [], 0, set(), set()
        for piece, long in zip(pieces, rough):
            more = {("call" if k == "call" else "jump", to) for _, k, to in piece[2] if k != "task"}
            if now and piece[0] is not None and size + long + 40 > BANK - 6 * len(stubs | more): groups.append(now); now, size, stubs, here = [], 0, set(), set()
            now.append(piece); here.add(piece[0]); size += long; stubs = {q for q in stubs | more if q[1] not in here or q[0] == "call"}
        groups.append(now); first = len(cart.banks); where = {}; laid = []
        for n, g in enumerate(groups):
            far = set(); size = sizes(g, far); laid.append(far); to = BASE
            for piece, long in zip(g, size):
                if piece[0] is not None: where[piece[0]] = first + n | 0x80, to
                to += long
        for n, g in enumerate(groups):
            out, late, stub, near = bytearray(), [], {}, []
            for k, (_, b, fix) in enumerate(g):
                start = len(out); out += b
                for place, kind, to in fix:
                    if not isinstance(kind, int): late.append((start + place, kind, to))
                    elif k in laid[n]: out += bytes([kind ^ 0x20, 3, 0x4C]); late.append((len(out), "jump", to)); out += b"\0\0"
                    else: out += bytes([kind, 0]); near.append((len(out), to))
            if n + 1 < len(groups): out += b"\x4C"; late.append((len(out), "jump", groups[n + 1][0][0])); out += b"\0\0"
            for place, to in near: assert where[to][0] == first + n | 0x80; out[place - 1] = where[to][1] - BASE - place & 255
            for place, kind, to in late:
                bank, address = where[to]
                if kind == "task": out[place:place + 3] = w(address) + bytes([bank]); continue
                if bank != first + n | 0x80 or kind == "call" and len(groups) > 1: # a routine may go on into the next bank and return from there
                    if (kind, to) not in stub: stub[kind, to] = BASE + len(out); out += b"\x20" + at("far_call" if kind == "call" else "far_jump") + w(address) + bytes([bank])
                    address = stub[kind, to]
                out[place:place + 2] = w(address)
            assert len(out) <= BANK, len(out); cart.banks.append(out)
            if len(out) < BANK - 12: cart.open.append(first + n)
        return where[0]
    return put
