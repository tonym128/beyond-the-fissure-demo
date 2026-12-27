#!/usr/bin/env python3
"""The game on floppies: floppy.py data WORK_DIR, before the program is made: packs the parts and writes disks.h; floppy.py disks WORK_DIR, after it.

Disk 1: the boot sectors, a sector that says which disk this is, the program, and the first parts. The others: from their third sector on,
the same without a program. A part is its script and shapes as one LZ4 block, and its sounds with 4 bits a sample (IMA ADPCM).
"""
import itertools, multiprocessing, struct, subprocess, sys
from pathlib import Path

SECTORS, FIRST, PROGRAM = 1760, 3, 128 # of a disk; where things begin; kept free for the program
ROOM = 0x80000 - 6880 * 2 - 0x4000 - 32000 * 5 # for the sounds: what is left of the first 512 KB (floppy.h)
STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449,
         494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493,
         10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
DIFF = [[(-1 if n & 8 else 1) * (s * (2 * (n & 7) + 1) >> 3) for n in range(16)] for s in STEPS]
NEXT = [[min(88, max(0, i + (-1, -1, -1, -1, 2, 4, 6, 8)[n & 7])) for n in range(16)] for i in range(89)]


def adpcm(sound):
    """Two samples a byte, the first in the high half. Never leaves 16 bits, so that the player need not look."""
    out, value, at = bytearray(), 0, 0; sound += bytes(len(sound) & 1); half = 0
    for k, x in enumerate(sound):
        want = (x - 256 if x > 127 else x) * 256 + 128; d = want - value; n = min(7, abs(d) * 4 // STEPS[at]) | (8 if d < 0 else 0)
        while not -32768 <= value + DIFF[at][n] <= 32767: n = n - 1 if n & 7 else n ^ 8
        value += DIFF[at][n]; at = NEXT[at][n]
        if k & 1: out.append(half | n)
        else: half = n << 4
    return bytes(out)


def lz4(data, work):
    a, b = work.with_suffix(".raw"), work.with_suffix(".lz4"); a.write_bytes(data)
    subprocess.run(["lz4", "-l", "-12", "-f", "-q", a, b], check=True); d = b.read_bytes()
    assert d[:4] == bytes((2, 0x21, 0x4C, 0x18)) and struct.unpack("<I", d[4:8])[0] == len(d) - 8
    return d[8:]


def _pack(file):
    b = file.read_bytes(); h = struct.unpack(">10I", b[:40]); body = h[4] + h[5] * 16 + h[8]; sound = b[40 + body:]; assert len(sound) == h[6]
    return h, body, lz4(b[40:40 + body], file), adpcm(sound), len(sound)


def words(text):
    """In the middle of 320x32, a bit a pixel."""
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new("1", (160, 16)); d = ImageDraw.Draw(im); font = ImageFont.load_default_imagefont(); w = d.textlength(text, font=font)
    d.text(((160 - w) // 2, 2), text, fill=1, font=font); return im.resize((320, 32), Image.NEAREST).tobytes()


def data(work):
    with multiprocessing.Pool(4) as pool: parts = pool.map(_pack, [work / f"part{i}" for i in range(1, 9)])
    up = lambda n: (n + 511) // 512
    needs = [up(len(a)) + up(len(s)) for _, _, a, s, _ in parts]; room = lambda d: SECTORS - FIRST - (PROGRAM if d == 0 else 0)
    splits = [c for n in range(1, 9) for c in itertools.combinations(range(1, 8), n - 1) if all(sum(needs[a:b]) <= room(d) for d, (a, b) in enumerate(zip((0, *c), (*c, 8))))]
    split = min(splits, key=lambda c: (len(c), -sum(c))) # the fewest disks, and the first change of them as late as can be
    disk, at, table = 1, FIRST + PROGRAM, []
    for i, (h, body, a, s, sound) in enumerate(parts):
        need = needs[i]
        if i in split: disk += 1; at = FIRST
        table.append((disk, at, len(a), body, at + up(len(a)), len(s), sound, h)); (work / f"packed{len(table)}").write_bytes(a.ljust(up(len(a)) * 512, b"\0") + s.ljust(up(len(s)) * 512, b"\0")); at += need
    print(f"{disk} disks:", ", ".join(f"part {i + 1} on {t[0]}, {(up(t[2]) + up(t[5])) // 2} KB" for i, t in enumerate(table)))
    pictures = b"".join(map(words, [f"INSERT DISK {d}" for d in range(1, disk + 1)] + ["LOADING"])); assert all(p[4] + 1024 <= ROOM for p in parts)
    (work / "disks.h").write_text("// written by consoles/amiga/floppy.py\n"
        f"enum {{ DISKS = {disk}, MOST_PACKED = {max(up(len(p[2])) * 512 for p in parts)}, MOST_BODY = {max(p[1] for p in parts)}, MOST_SOUNDS = {ROOM} }};\n"
        "static const struct { u16 disk, at; u32 packed, body; u16 sound_at; u32 sound_packed, sound, head[10]; } kDisk[] = {\n"
        + "".join(f"    {{{t[0]}, {t[1]}, {t[2]}, {t[3]}, {t[4]}, {t[5]}, {t[6]}, {{{', '.join(map(str, t[7]))}}}}},\n" for t in table) + "};\n"
        + "static const u16 kSteps[] = {" + ", ".join(map(str, STEPS)) + "};\n"
        + "static const u8 kWords[DISKS + 1][32 * 40] = {\n" + ",\n".join("{" + ",".join(map(str, pictures[d * 1280:d * 1280 + 1280])) + "}" for d in range(disk + 1)) + "};\n")
    import json; (work / "disks.json").write_text(json.dumps([t[:7] for t in table]))


def hunks(file):
    """(the program and its data in one piece, bytes with what begins as 0, places that hold an address)"""
    d = struct.unpack(f">{len(file) // 4}I", file[:len(file) // 4 * 4]); assert d[0] == 0x3F3 and d[1] == 0; n = d[2]; sizes = [x & 0x3FFFFFFF for x in d[5:5 + n]]; at = 5 + n
    base = [4 * sum(sizes[:i]) for i in range(n)]; image = bytearray(4 * sum(sizes)); places, i, used = [], 0, 0
    while at < len(d):
        kind = d[at] & 0x3FFFFFFF; at += 1
        if kind in (0x3E9, 0x3EA): k = d[at]; image[base[i]:base[i] + 4 * k] = struct.pack(f">{k}I", *d[at + 1:at + 1 + k]); used = max(used, base[i] + 4 * k); at += 1 + k
        elif kind == 0x3EB: at += 1
        elif kind == 0x3EC:
            while d[at]:
                k, to = d[at], d[at + 1]
                for p in d[at + 2:at + 2 + k]: p += base[i]; image[p:p + 4] = struct.pack(">I", struct.unpack(">I", image[p:p + 4])[0] + base[to]); places.append(p)
                at += 2 + k
            at += 1
        elif kind == 0x3F2: i += 1
        else: raise SystemExit(f"a hunk of kind {kind:x}")
    return bytes(image[:used]), len(image), places


def disks(work):
    import json; table = json.loads((work / "disks.json").read_text()); image, size, places = hunks((work / "Fissure").read_bytes())
    program = image + struct.pack(f">{len(places)}I", *places); length = (len(program) + 511) // 512 * 512; assert length <= PROGRAM * 512, length
    boot = bytearray((work / "boot.bin").read_bytes()); assert len(boot) <= 1024; boot[-20:] = struct.pack(">5I", length, size, len(image) // 4, len(places), (max(t[3] for t in table) + 7) // 4 * 4); boot = boot.ljust(1024, b"\0")
    total = 0
    for x in struct.unpack(">256I", boot): total += x; total = (total & 0xFFFFFFFF) + (total >> 32)
    boot[4:8] = struct.pack(">I", ~total & 0xFFFFFFFF)
    for k in range(1, table[-1][0] + 1):
        d = bytearray(SECTORS * 512); d[1024:1536] = struct.pack(">4s2H", b"BTF!", k, 1).ljust(512, b"\0")
        if k == 1: d[:1024] = boot; d[1536:1536 + len(program)] = program
        for i, t in enumerate(table):
            if t[0] == k: p = (work / f"packed{i + 1}").read_bytes(); d[t[1] * 512:t[1] * 512 + len(p)] = p
        assert len(d) == SECTORS * 512; (work / f"disk{k}.adf").write_bytes(d)
    print(f"program {len(image)} bytes, {size} in memory, {len(places)} addresses")


if __name__ == "__main__": {"data": data, "disks": disks}[sys.argv[1]](Path(sys.argv[2]))
