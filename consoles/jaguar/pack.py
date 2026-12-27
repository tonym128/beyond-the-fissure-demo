#!/usr/bin/env python3
"""Lays the game's data out for the Jaguar's cartridge: pack.py ORIGINAL_DIR OUT_DIR. The sounds are played where they lie."""
import importlib.util, struct, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SRC, OUT = Path(sys.argv[1]), Path(sys.argv[2])
spec = importlib.util.spec_from_file_location("megadrive_pack", ROOT / "consoles/megadrive/pack.py")
md = importlib.util.module_from_spec(spec); spec.loader.exec_module(md)
sys.path.insert(0, str(ROOT / "tools"))
from port_to_original import their_rate
RATE = 26593900 / 64 / 20 # of the sound program: the clock, 64 a sample, SCLK + 1


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    res, asm, sounds = md.resources(), ['    .section .rodata_bin,"a"'], {}
    def put(name, data):
        (OUT / f"{name}.bin").write_bytes(data); asm.append(f'    .align 4\n    .global {name}\n{name}:\n    .incbin "{name}.bin"\n    .align 4')
    parts, used, most = [], set(), 0
    for i, p in enumerate(md.PARTS):
        a = md.actors(res, p); body = [res[p[0]][:1024], res[p[1]], res[p[2]], res[a]] # behind the palettes they still count from the start
        body = [b + bytes(-len(b) % 4) for b in body]; most = max(most, sum(map(len, body)))
        names = [f"part{i}_{k}" for k in ("pal", "code", "shapes", "actors")]
        for n, b in zip(names, body): put(n, b)
        parts.append("{" + ", ".join(f"{{{n}, {len(b)}}}" for n, b in zip(names, body)) + "}")
        used |= md.sounds(res[p[1]])
    table = []
    for r, note in sorted(used):
        if r not in res: continue
        first, loop = struct.unpack(">HH", res[r][:4])
        if r not in sounds: sounds[r] = f"sound{r}"; put(sounds[r], res[r][8:8 + 2 * (first + loop)])
        table.append(f"    {{{r}, {note}, {sounds[r]}, {2 * (first + loop)}, {2 * loop}, {round(their_rate(note) / RATE * 65536)}}},")
    (OUT / "data.s").write_text("\n".join(asm) + "\n")
    names = [l.split()[1] for l in "\n".join(asm).split("\n") if ".global" in l]
    (OUT / "data.h").write_text("// written by consoles/jaguar/pack.py\n" + "".join(f"extern const u8 {n}[];\n" for n in names) + f"enum {{ MOST_DATA = {most} }};\n"
        + "static const struct { const u8 *at; u32 size; } kParts[][4] = {\n    " + ",\n    ".join(parts) + "};\n"
        + "static const struct { u16 res, note; const u8 *data; u32 size, again, step; } kSounds[] = {\n" + "\n".join(table) + "\n};\n")


if __name__ == "__main__": main()
