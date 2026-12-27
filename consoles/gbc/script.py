"""The game's scripts as programs of the Game Boy's processor, in banks of 16 KB for 4000. As for the Game Gear (../sms/script.py, which reads the
scripts), but this processor has fewer ways to get at memory. Its variables are 256 words from VARS on.

Where a bank ends the program goes on in the next one. What leads into another bank goes over a stub at the end of its own:
call far_jump or far_call, .dw address, .db bank.
"""
import importlib.util, struct
from pathlib import Path
import bake

spec = importlib.util.spec_from_file_location("sms_script", Path(__file__).resolve().parent.parent / "sms/script.py")
sms = importlib.util.module_from_spec(spec); spec.loader.exec_module(sms); instructions = sms.instructions
VARS = 0xC000
MINUS = b"\x7D\x93\x6F\x7C\x9A\x67" # hl = a:l = hl - de


def translate(code, engine, shape):
    """engine: {name: address}; shape(where, moves?): ("put" or "move" or "zoom", bank, address). Gives a function that puts the program into a Cartridge, and
    returns where it begins."""
    lo = lambda v: v & 255; w = lambda v: struct.pack("<H", v & 0xFFFF); var = lambda n: w(VARS + 2 * n)
    listing = instructions(code); pieces = [] # (at, bytes, [(place, kind, to)]): kind "to": an address here, "task": a bank and an address
    for i, (at, o, v, after) in enumerate(listing):
        b, fix = bytearray(), []
        call = lambda n: b"\xCD" + w(engine[n])
        def jump(op, to): b.append(op); fix.append((len(b), "call" if op == 0xCD else "jump", to)); b.extend(b"\0\0")
        def hl(x): return b"\x21" + var(x[1]) + b"\x2A\x66\x6F" if x[0] == "v" else b"\x21" + w(x[1])
        def de(x): return b"\xFA" + var(x[1]) + b"\x5F\xFA" + w(VARS + 2 * x[1] + 1) + b"\x57" if x[0] == "v" else b"\x11" + w(x[1])
        store_hl = lambda to: b"\x7D\xEA" + w(to) + b"\x7C\xEA" + w(to + 1)
        save = lambda n: store_hl(VARS + 2 * n)
        if o == 0x80:
            where, x, y, z = v; how, bank, record = shape(where)
            if how == "put": b += b"\x3E" + bytes([bank]) + b"\x21" + w(record) + call("put")
            elif how != "none":
                if how == "zoom": b += hl(z) + store_hl(engine["_zoom_now"])
                b += hl(x) + de(y) + b"\x3E" + bytes([bank]) + b"\x01" + w(record) + call(how)
        elif o == 0: b += b"\x3E" + bytes([v[1] & 255]) + b"\xEA" + var(v[0]) + b"\x3E" + bytes([v[1] >> 8 & 255]) + b"\xEA" + w(VARS + 2 * v[0] + 1)
        elif o == 1: b += b"\xFA" + var(v[1]) + b"\xEA" + var(v[0]) + b"\xFA" + w(VARS + 2 * v[1] + 1) + b"\xEA" + w(VARS + 2 * v[0] + 1)
        elif o == 2: b += hl(("v", v[0])) + de(("v", v[1])) + b"\x19" + save(v[0])
        elif o == 3:
            n = v[1] & 0xFFFF
            b += hl(("v", v[0])) + (b"\x23" * n if n < 4 else b"\x2B" * (65536 - n) if n > 65532 else b"\x11" + w(n) + b"\x19") + save(v[0])
        elif o == 0x13: b += hl(("v", v[0])) + de(("v", v[1])) + MINUS + save(v[0])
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
            n = v[0] & 63; b += b"\x21"; fix.append((len(b), "task", v[1])); b += b"\0\0\x3E\0\xEA" + w(engine["_next_bank"] + n) + store_hl(engine["_next_at"] + 2 * n)
        elif o == 9: b += hl(("v", v[0])) + b"\x2B" + save(v[0]) + b"\x7C\xB5"; jump(0xC2, v[1])
        elif o == 0xa:
            how, x, y, to = v
            if how < 2:
                if y == ("i", 0): b += hl(("v", x)) + b"\x7C\xB5"
                elif y[0] == "i": b += hl(("v", x)) + b"\x11" + w(-y[1]) + b"\x19\x7C\xB5"
                else: b += hl(("v", x)) + de(y) + MINUS + b"\xB5"
                jump(0xCA if how == 0 else 0xC2, to)
            elif how < 6: # below: carry after "less" (hl < de, with their signs)
                first, second = (y, ("v", x)) if how in (2, 5) else (("v", x), y)
                b += hl(first) + de(second) + call("less"); jump(0xDA if how in (2, 4) else 0xD2, to)
        elif o == 0xb: b += b"\x3E" + bytes([v[0]]) + b"\xEA" + w(engine["_next_palette"])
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
