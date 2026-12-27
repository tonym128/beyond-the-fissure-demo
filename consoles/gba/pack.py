#!/usr/bin/env python3
"""Lays the game's data out for the Game Boy Advance: pack.py ORIGINAL_DIR OUT_DIR. Unpacked, as the console reads it in place."""
import importlib.util, struct, sys
from pathlib import Path
import numpy as np

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("original", HERE.parent / "megadrive/pack.py") # reads the game's files
G = importlib.util.module_from_spec(spec); spec.loader.exec_module(G)
OUT = G.OUT
RATE = 16777216 / 924 # 304 samples in a picture of the console's, exactly
W, H = 240, 150


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    res = G.resources(); used = set()
    for _, code, _, _ in G.PARTS: used |= G.sounds(res[code])
    sys.path.insert(0, str(G.ROOT / "tools"))
    from port_to_original import their_rate
    asm, table, made, total = ["    .section .rodata"], [], {}, 0

    def put(name, data):
        (OUT / f"{name}.bin").write_bytes(data)
        asm.append(f"    .balign 4\n    .global {name}\n{name}:\n    .incbin \"{name}.bin\"")
    for n in sorted({r for p in G.PARTS for r in (p[1], p[2], G.actors(res, p))}): put(f"res{n}", res[n])
    for n in sorted({p[0] for p in G.PARTS}): # 4 bits a colour to the console's 5
        five = lambda c: c << 1 | c >> 3
        put(f"pal{n}", struct.pack("<512H", *(five(c & 15) << 10 | five(c >> 4 & 15) << 5 | five(c >> 8 & 15) for c in struct.unpack(">512H", res[n][:1024]))))
    for r, note in sorted(used):
        if r not in res: continue
        d = res[r]; length, loop = (2 * x for x in struct.unpack(">HH", d[:4]))
        x = np.frombuffer(d[8:8 + length + loop], np.int8).astype(float)
        n = max(1, round(len(x) * RATE / their_rate(note)))
        y = np.interp(np.arange(n) * len(x) / n, np.arange(len(x)), x)
        if not loop:
            loud = np.flatnonzero(np.abs(y) >= 1.5); y = y[:loud[-1] + 1 if len(loud) else 1] # without the silence behind it
        data = np.clip(np.round(y), -127, 127).astype(np.int8).tobytes()
        name = made.get(data)
        if not name: name = made[data] = f"snd{r}_{note}"; put(name, data); total += len(data)
        again = min(round(length * n / len(x)), len(data) - 1) if loop else -1 # where it goes on from its end
        table.append(f"    {{{r}, {note}, {name}, {len(data)}, {again}}},")
    names = [l.split()[1] for l in "\n".join(asm).split("\n") if ".global" in l]
    xs = [min(max((x * W * 2 + 320) // 640, -W * 4), W * 4) for x in range(-1024, 2048)]
    ys = [min(max((y * H * 2 + 200) // 400, -H * 4), H * 4) for y in range(-1024, 2048)]
    (OUT / "data.s").write_text("\n".join(asm) + "\n")
    (OUT / "data.h").write_text("// written by consoles/gba/pack.py\n" + "".join(f"extern const u8 {n}[];\n" for n in names)
        + "static const struct { const u8 *pal, *code, *shapes, *actors; } kParts[] = {\n" + "".join(f"    {{pal{a}, res{b}, res{c}, res{G.actors(res, (a, b, c, d))}}},\n" for a, b, c, d in G.PARTS) + "};\n"
        + "static const struct { u8 res, note; const u8 *data; s32 size, again; } kSounds[] = {\n" + "\n".join(table) + "\n};\n"
        + f"static const s16 kX[] = {{{','.join(map(str, xs))}}};\nstatic const s16 kY[] = {{{','.join(map(str, ys))}}};\n"
        + "static const u16 kInverse[] = {0,65535," + ",".join(str(65536 // n) for n in range(2, 1300)) + "};\n")
    print(f"{len(table)} sounds, {total} bytes")


main()
