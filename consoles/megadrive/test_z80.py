"""Runs the sound driver (z80.py) without a console: does a sample go out in time, always, and is it the right one?"""
import itertools, sys
import numpy as np
import z80

code, volumes, work = z80.driver()
ops = {}
for name, (b, cycles) in z80.I.items(): ops[bytes(int(x, 16) for x in b.split() if x not in "nwd")] = name, [x for x in b.split() if x in "nwd"], cycles


def run(rom, commands, busy, seconds):
    """commands: {time: [(address, bytes)]}; busy: [(from, to)]. Gives [(time, sample)] and the times the cartridge was read."""
    m = bytearray(z80.SIZE); m[:len(code)] = code; m[z80.VOLUMES:z80.VOLUMES + 4096] = volumes
    a = b = c = d = e = h = l = 0; f = dict(z=0, c=0, v=0, m=0); sp = ix = pc = t = 0; bank = 0; other = [0] * 6; out, reads = [], []
    commands = sorted(commands.items()); s8 = lambda v: v - 256 if v > 127 else v
    def rd(x):
        if x < 0x2000: return m[x]
        if x >= 0x8000: reads.append(t); return rom[(bank << 15 | x & 0x7FFF) % len(rom)]
        return 0
    def wr(x, v):
        nonlocal bank
        if x < 0x2000: m[x] = v
        elif x == 0x6000: bank = bank >> 1 | (v & 1) << 8
        elif x == 0x4001: out.append((t, v))
    def add(x, y, k=0):
        r = x + y + k; f.update(z=r & 255 == 0, c=r > 255, v=not -128 <= s8(x) + s8(y) + k <= 127, m=r >> 7 & 1); return r & 255
    def logic(v): f.update(z=v == 0, c=0, v=0, m=v >> 7); return v
    while t < seconds * 3579545:
        while commands and commands[0][0] <= t:
            for x, v in commands.pop(0)[1]: m[x:x + len(v)] = v
        m[z80.BUSY] = any(p <= t < q for p, q in busy)
        k = bytes(m[pc:pc + 1]); k = k if k in ops else bytes(m[pc:pc + 2]); name, args, cycles = ops[k]; pc += len(k); n = 0
        for x in args:
            n = m[pc] | m[pc + 1] << 8 if x == "w" else m[pc]; pc += 2 if x == "w" else 1
        t += cycles; op, _, arg = name.partition(" "); to, _, frm = arg.partition(",")
        if name == "exx": b, c, d, e, h, l, other = *other, [b, c, d, e, h, l]
        elif op == "jp":
            if not frm or dict(z=f["z"], nz=not f["z"], nc=not f["c"], po=not f["v"], m=f["m"])[to]: pc = n
        elif op == "jr":
            if not f["z"]: pc -= 3
            else: t -= 5
        elif op == "djnz":
            b = b - 1 & 255
            if b: pc += s8(k[1]) if len(k) > 1 else 0
        elif name == "pop de": e, d = rd(sp), rd(sp + 1); sp += 2
        elif op == "ld":
            hl = h << 8 | l; v = {"a": a, "b": b, "c": c, "d": d, "e": e, "h": h, "l": l, "n": n, "w": n, "(hl)": 0, "hl": hl, "ixl": ix & 255}.get(frm)
            if frm == "(bc)": v = rd(b << 8 | c)
            elif frm == "(hl)": v = rd(hl)
            elif frm == "(w)": v = rd(n)
            elif frm == "(ix+d)": v = rd(ix + n)
            if to == "a": a = v
            elif to == "b": b = v
            elif to == "c": c = v
            elif to == "d": d = v
            elif to == "h": h = v
            elif to == "l": l = v
            elif to == "sp": sp = v
            elif to == "ix": ix = v
            elif to == "de": d, e = v >> 8, v & 255
            elif to == "bc": b, c = v >> 8, v & 255
            elif to == "hl": h, l = v >> 8, v & 255
            elif to == "(hl)": wr(hl, v)
            elif to == "(w)": wr(n, v)
            elif to == "(ix+d)": wr(ix + n, v)
            else: raise SystemExit(name)
        elif name == "add ix,de": ix = ix + (d << 8 | e) & 65535
        elif name == "add hl,de": v = (h << 8 | l) + (d << 8 | e); h, l = v >> 8 & 255, v & 255
        elif name == "dec hl": v = (h << 8 | l) - 1 & 65535; h, l = v >> 8, v & 255
        elif name == "inc hl": v = (h << 8 | l) + 1 & 65535; h, l = v >> 8, v & 255
        elif op in ("add", "adc"): a = add(a, {"d": d, "n": n, "(hl)": rd(h << 8 | l)}[frm], f["c"] if op == "adc" else 0)
        elif name == "sub (hl)": r = a - rd(h << 8 | l); f.update(z=r == 0, c=r < 0); a = r & 255
        elif name == "neg": f.update(z=a == 0, c=a != 0); a = -a & 255
        elif name == "cp n": f.update(z=a == n, c=a < n)
        elif op == "or": a = logic(a | {"a": a, "l": l, "n": n}[arg.split(",")[-1]])
        elif name == "xor a": a = logic(0)
        elif name == "dec a": a = a - 1 & 255; f["z"] = a == 0
        elif name == "rrca": a = a >> 1 | (a & 1) << 7
        elif name == "inc c": c = c + 1 & 255; f["z"] = c == 0
        elif name == "inc l": l = l + 1 & 255; f["z"] = l == 0
        elif name not in ("di", "nop"): raise SystemExit(name)
    return out, reads


def voice(at, blocks, again, volume): return bytes([at & 255, 0x80 | at >> 8 & 127, at >> 15 & 255, blocks & 255, blocks >> 8, again, 0x10 | volume])


GRACE = 460 # cycles from setting `busy` until it is safe: main.c waits that long
rng = np.random.default_rng(1); rom = rng.integers(-31, 32, 1 << 17).astype(np.int8)
starts = [(0, 0x7F40, 40, 0, 15), (1, 0x10000, 10, 1, 9), (2, 0x12340, 30, 0, 4), (3, 0x1FF0 * 8 & ~63, 25, 0, 15)]
commands = {20000 + 9000 * v: [(z80.VOICES + 16 * v + 8, voice(at, n, again, vol)), (z80.VOICES + 16 * v + 7, b"\1")] for v, at, n, again, vol in starts}
busy = [(400000 + 119000 * i, 422000 + 119000 * i) for i in range(12)] # 6 ms in every 33: more than the game does. In every 17 is too much: with 4 voices the driver falls behind
out, reads = run(rom.tobytes(), commands, busy, .5)
times = np.array([t for t, _ in out]); gaps = np.diff(times[2:]); print(len(out), "samples out; time between them", gaps.min(), "to", gaps.max(), "cycles, on average", round(gaps.mean(), 2))
got = np.array([v for _, v in out]).astype(int) - 128
late = [t for t in reads if any(p + GRACE < t < q for p, q in busy)]; print("cartridge read while it must not be:", len(late), "times")
table = np.frombuffer(volumes, np.int8).reshape(16, 256); ok = 0
m = min(len(got), 8000); voices = []
for v, at, n, again, vol in starts: x = table[vol][rom[at:at + n * 64].view(np.uint8)].astype(int); voices.append(np.tile(x, 20) if again else x)
begins, wrong, first = None, m + 1, np.flatnonzero(got)[0]; first -= (first - 2) % 64 # two samples go out while it starts
for ks in itertools.product(range(4), repeat=4): # each begins with one of the next blocks
    want = np.zeros(m + 14000, int)
    for x, k in zip(voices, ks): want[first + 64 * k:first + 64 * k + len(x)] += x
    n = int((want[:m] != got[:m]).sum())
    if n < wrong: begins, wrong = [int(first) + 64 * k for k in ks], n
print("voices begin at", begins, "; samples that are not right:", wrong, "of", m)
sys.exit(int(bool(gaps.max() > 475 or gaps.min() < 415 or abs(gaps.mean() - z80.PERIOD) > 2 or len(late) > 0 or wrong > 0)))
