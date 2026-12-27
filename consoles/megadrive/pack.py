#!/usr/bin/env python3
"""Lays the game's data out for the Mega Drive: pack.py ORIGINAL_DIR OUT_DIR KEYS_FILE. Unpacked, as the console reads it in place.

Most shapes are drawn here already (ready.py); the scripts have the numbers of the shapes in place of their addresses."""
import struct, sys
from pathlib import Path
import numpy as np

SRC, OUT = Path(sys.argv[1]), Path(sys.argv[2])
ROOT = Path(__file__).resolve().parent.parent.parent
PARTS = [(20, 21, 22, 0), (23, 24, 25, 0), (26, 27, 28, 17), (29, 30, 31, 17), (32, 33, 34, 17), (35, 36, 37, 0), (38, 39, 40, 17), (41, 42, 43, 17), (125, 126, 127, 0)]
SPACE = (4 << 20) - 90000 # for all that is here: the rest is the program
W, H = 208, 160


def unpack(src, size):
    """ByteKiller: packed from the end, a word at a time."""
    word = lambda at: struct.unpack(">I", src[at:at + 4])[0]
    assert word(len(src) - 4) == size
    bits, at, check = word(len(src) - 12), len(src) - 16, word(len(src) - 8) ^ word(len(src) - 12)
    out, d = bytearray(size), size - 1

    def get(n):
        nonlocal bits, at, check
        v = 0
        for _ in range(n):
            b = bits & 1; bits >>= 1
            if not bits:
                w = word(at); at -= 4; check ^= w; b = w & 1; bits = w >> 1 | 0x80000000
            v = v << 1 | b
        return v
    while d >= 0:
        if get(1):
            k = get(2)
            if k == 3: n, off = get(8) + 9, 0
            elif k == 2: n = get(8) + 1; off = get(12)
            else: n = k + 3; off = get(k + 9)
        elif get(1): off = get(8); n = 2
        else: n, off = get(3) + 1, 0
        for _ in range(n):
            out[d] = out[d + off] if off else get(8)
            d -= 1
    assert check == 0
    return bytes(out)


def resources():
    lst = (SRC / "memlist.bin").read_bytes(); out = {}
    for n in range(len(lst) // 20):
        e = lst[n * 20:n * 20 + 20]
        if e[0] == 255: break
        bank, off, packed, size = e[7], *struct.unpack(">I", e[8:12]), *struct.unpack(">H", e[14:16]), *struct.unpack(">H", e[18:20])
        if size:
            raw = (SRC / f"bank{bank:02x}").read_bytes()[off:off + packed]
            out[n] = raw if packed == size else unpack(raw, size)
    return out


def actors(res, part):
    """The resource with a part's actors. Parts without a slot for them have their own behind the palettes, from byte 2048 on."""
    return part[3] or (part[0] if len(res[part[0]]) > 2048 else 17)


def sounds(code):
    """The (resource, note) pairs a script can play: every instruction that can be reached is read."""
    size = {0: 3, 1: 2, 2: 2, 3: 3, 5: 0, 6: 0, 0xb: 2, 0xc: 3, 0xd: 1, 0xe: 2, 0xf: 2, 0x10: 1, 0x11: 0, 0x12: 5, 0x13: 2, 0x14: 3, 0x15: 3, 0x16: 3, 0x17: 3, 0x18: 5, 0x19: 2, 0x1a: 5}
    todo, seen, found = [0], set(), set()
    word = lambda p: code[p] << 8 | code[p + 1]
    while todo:
        p = todo.pop()
        while p not in seen:
            seen.add(p); o = code[p]; p += 1
            if o & 0x80: p += 3
            elif o & 0x40: p += 2 + (1 if o & 0x30 else 2) + (1 if o & 0x0c else 2) + (o & 3 in (1, 2))
            elif o == 7: p = word(p)
            elif o == 4: todo.append(word(p)); p += 2
            elif o == 8: todo.append(word(p + 1)); p += 3
            elif o == 9: todo.append(word(p + 1)); p += 3
            elif o == 0xa: p += 4 if code[p] & 0x40 and not code[p] & 0x80 else 3; todo.append(word(p)); p += 2
            else:
                assert o in size, (hex(p), hex(o))
                if o == 0x18 and code[p + 3]: found.add((word(p), code[p + 2]))
                assert o not in (0x12, 0x1a), "this game has no text or tracked music for the engine to know"
                p += size[o]
                if o in (5, 0x11): break
    return found


def main():
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
    import bake, ready, shapes, z80 # only here: other consoles use what is above, and have modules of these names
    RATE = 3579545 / z80.PERIOD # of the sound driver
    OUT.mkdir(parents=True, exist_ok=True)
    res = resources(); used = set()
    for _, code, _, _ in PARTS: used |= sounds(res[code])
    sys.path.insert(0, str(ROOT / "tools"))
    from port_to_original import their_rate
    asm, table, made, total = ["    .section .rodata_bin,\"a\""], [], {}, 0

    def put(name, data, align):
        (OUT / f"{name}.bin").write_bytes(data)
        asm.append(f"    .align {align}\n    .global {name}\n{name}:\n    .incbin \"{name}.bin\"")
    for n in sorted({p[0] for p in PARTS}): # 4 bits a colour to the console's 3, as 0000BBB0GGG0RRR0
        pal = struct.unpack(">512H", res[n][:1024]); three = lambda c: (c * 7 + 7) // 15
        put(f"pal{n}", struct.pack(">512H", *(three(c & 15) << 9 | three(c >> 4 & 15) << 5 | three(c >> 8 & 15) << 1 for c in pal)), 2)
    for r, note in sorted(used):
        if r not in res: continue
        d = res[r]; length, loop = (2 * x for x in struct.unpack(">HH", d[:4]))
        x = np.frombuffer(d[8:8 + length + loop], np.int8).astype(float)
        rate = their_rate(note)
        n = max(1, round(len(x) * RATE / rate))
        if loop: n = max(z80.BLOCK, round(n / z80.BLOCK) * z80.BLOCK) # it plays whole blocks
        if rate > RATE: # without what is too high to be there afterwards
            f = np.fft.rfft(x); f[int(len(x) * RATE / rate / 2):] = 0; x = np.fft.irfft(f, len(x))
        y = np.interp(np.arange(n) * len(x) / n, np.arange(len(x)), x)
        if not loop:
            loud = np.flatnonzero(np.abs(y) >= 2.5); y = y[:loud[-1] + 1 if len(loud) else 1] # without the silence behind it
        data = np.clip(np.round(y), -127, 127).astype(np.int8).tobytes()
        data += bytes(-len(data) % z80.BLOCK)
        name = made.get(data)
        if not name: name = made[data] = f"snd{r}_{note}"; put(name, data, z80.BLOCK); total += len(data)
        table.append(f"    {{{r}, {note}, {int(loop > 0)}, {name}, {len(data) // z80.BLOCK}}},")
    code_z80, volumes, _ = z80.driver(); put("z80_code", code_z80, 2); put("z80_volumes", volumes, 2); put("silence", bytes(z80.BLOCK), z80.BLOCK)

    # the shapes get what the rest leaves
    segment = [{False: p[2], True: actors(res, p)} for p in PARTS]; draws = [bake.draws(res[p[1]]) for p in PARTS]
    key_at = {(i, d[0]): (segment[i][d[2]], d[3], d[4], d[5]) for i in range(len(draws)) for d in draws[i]}
    keys = sorted(set(key_at.values()), key=str); number = {k: i for i, k in enumerate(keys)}; assert len(keys) < 32768
    uses = {}
    codes = [res[p[1]] for p in PARTS]
    for part, where, x, y, size, stretch, n in shapes.uses_of(OUT, sys.argv[3], codes) + shapes.wandering(OUT, sys.argv[3], codes): uses.setdefault(key_at[part, where], {}).setdefault((x, y, size), []).append((stretch, n))
    rooms = {k: True for k in keys}
    for i, ds in enumerate(draws):
        for d in ds: rooms[key_at[i, d[0]]] &= d[6]
    taken = sum((OUT / l.split('"')[1]).stat().st_size for l in "\n".join(asm).split("\n") if ".incbin" in l) + sum(len(res[p[1]]) for p in PARTS) + 24 * len(keys)
    done, stay, say = ready.choose(res, keys, {k for k, v in rooms.items() if v}, uses, SPACE - taken); print(say)
    for n, (d, _) in stay.items(): put(f"polygons{n}", d, 2)
    blob, at = bytearray(), {}
    for k in keys:
        for way, data in sorted(done[k].items()):
            if data not in at: at[data] = len(blob); blob += data
    put("ready_shapes", bytes(blob), 2); asm.append("    .align 2\n    .global items\nitems:"); lists = []
    for i, k in enumerate(keys): # {what it is, how many ways, its polygons, the file they are in, the ways}
        ways = done[k]; there = k[0] in stay and k[1] in stay[k[0]][1]; polygons = f"polygons{k[0]}+{stay[k[0]][1][k[1]]}, polygons{k[0]}" if there else "0, 0"
        asm.append(f"    .long item{i}")
        if k[2] and ways: kind, rest = 0, [f"ready_shapes+{at[d]}" for d in ways.values()]
        elif k[2] is None and k[3] is not None and ways: kind, rest = 1, [f"ready_shapes+{at[ways[k[3], l]]}" if (k[3], l) in ways else "0" for l in range(8)]
        elif ways: kind, rest = 2, [x for (size, lie), d in sorted(ways.items()) for x in (str(size << 3 | lie), f"ready_shapes+{at[d]}")]
        else: kind, rest = 3, []
        lists.append(f"item{i}: .word {kind}, {len(ways)}\n    .long " + ", ".join([polygons, *rest]))
    asm += lists
    for i, p in enumerate(PARTS):
        code = bytearray(res[p[1]])
        for d in draws[i]: n = number[key_at[i, d[0]]] | (0x8000 if d[1] else 0); code[d[0]:d[0] + 2] = n.to_bytes(2, "big")
        put(f"code{i}", bytes(code), 2)
    names = [l.split()[1] for l in "\n".join(asm).split("\n") if ".global" in l]
    xs = [min(max((x * W * 2 + 320) // 640, -W * 4), W * 4) for x in range(-1024, 2048)]
    ys = [min(max((y * H * 2 + 200) // 400, -H * 4), H * 4) for y in range(-1024, 2048)]
    (OUT / "ready.inc").write_text(ready.assembly())
    (OUT / "data.s").write_text("\n".join(asm) + "\n")
    (OUT / "data.h").write_text("// written by consoles/megadrive/pack.py\n" + f"enum {{ VOICES = {z80.VOICES}, VOLUMES = {z80.VOLUMES}, BUSY = {z80.BUSY}, Z80_CODE = {len(code_z80)}, TALL = {ready.TALL} }};\n" + "".join(f"extern const u8 {n}[];\n" for n in names if n != "items")
        + "static const struct { const u8 *pal, *code; } kParts[] = {\n" + "".join(f"    {{pal{p[0]}, code{i}}},\n" for i, p in enumerate(PARTS)) + "};\n"
        + "static const struct { u8 res, note; u16 loop; const u8 *data; u16 blocks; } kSounds[] = {\n" + "\n".join(table) + "\n};\n"
        + f"static const s16 kX[] = {{{','.join(map(str, xs))}}};\nstatic const s16 kY[] = {{{','.join(map(str, ys))}}};\n"
        + "static const u16 kInverse[] = {0,65535," + ",".join(str(65536 // n) for n in range(2, 1300)) + "};\n")
    print(f"{len(table)} sounds, {total} bytes")


if __name__ == "__main__": main()
