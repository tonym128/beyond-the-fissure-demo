#!/usr/bin/env python3
"""Lays the game's data out for the Super Nintendo: pack.py ORIGINAL_DIR OUT_DIR REPLAY_KEYS [plain]. Writes data.inc, data.bin and spc.bin."""
import importlib.util, re, struct, subprocess, sys
from pathlib import Path
import numpy as np

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("original", HERE.parent / "megadrive/pack.py") # reads the game's files
G = importlib.util.module_from_spec(spec); spec.loader.exec_module(G)
sys.path[:0] = [str(HERE), str(HERE.parent), str(G.ROOT / "tools")]
import bake, ready, script, shapes, spc
from port_to_original import their_rate
OUT = G.OUT
PLAIN = "plain" in sys.argv # for a cartridge without the SA-1
RATE, W, H = 8000 if PLAIN else 16000, 224, 160
BLOCKS, MOST = 28, 3 # sound goes over in pieces of 28 blocks, 252 bytes, at most 3 at a time
START = 0x10000 if PLAIN else 0x8000 # where the data begins in the cartridge, after the program


def stream(y, again, brr):
    """A sound as chunks: a byte with the number of pieces and the pieces; then 0, or 255 and the address to go on from."""
    unit = BLOCKS * 16
    pad = lambda n: -n % unit
    if again is not None: # what repeats has to be whole pieces: a little faster or slower does it
        n = max(1, round((len(y) - again) / unit)) * unit
        tail = np.interp(np.arange(n) * (len(y) - again) / n, np.arange(len(y) - again), y[again:])
        head = y[:again]; head = np.concatenate([np.zeros(pad(len(head))), head]); y = np.concatenate([head, tail]); again = len(head)
    else: y = np.concatenate([y, np.zeros(pad(len(y)))])
    raw = bytearray(subprocess.run([brr, str(again // 16 if again else -1)], input=np.clip(np.round(y * 250), -32768, 32767).astype("<i2").tobytes(), stdout=subprocess.PIPE, check=True).stdout)
    pieces = len(raw) // (BLOCKS * 9); first = (again or 0) // unit
    out, at, where = bytearray(), 0, None
    while at < pieces:
        n = min(1 if at == 0 else MOST, pieces - at)
        if at < first: n = min(n, first - at)
        if again is not None and at == first: where = len(out)
        part = raw[at * BLOCKS * 9:(at + n) * BLOCKS * 9]
        at += n
        part[-9] |= 3 if at < pieces or again is not None else 1 # on to the other half, or the end
        out += bytes([n]) + part
    return bytes(out), where


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    brr = OUT / "brr"
    subprocess.run(["gcc", "-O2", "-o", brr, HERE / "brr.c"], check=True)
    res = G.resources(); used = set()
    for _, code, _, _ in G.PARTS: used |= G.sounds(res[code])
    blob, at, inc, made = bytearray(), {}, [], {}
    far = lambda n: f"${0xC00000 + START + n:06X}"

    def put(data):
        blob.extend(bytes(-len(blob) % 2)); n = len(blob); blob.extend(data); return n
    bank = lambda n: (0xC00000 + START + n) & 0xFFFF
    def in_bank(make): # what must not cross into the next 64 KB; make(address) gives it
        size = len(make(0)); blob.extend(bytes(-len(blob) % 2))
        if bank(len(blob)) + size > 0x10000: blob.extend(bytes(0x10000 - bank(len(blob))))
        return put(make(bank(len(blob))))
    codes = {p[1] for p in G.PARTS}
    for n in sorted({r for p in G.PARTS for r in (p[1], p[2], G.actors(res, p))}):
        if not PLAIN: at[n] = put(res[n])
    five = lambda c: c << 1 | c >> 3
    for n in sorted({p[0] for p in G.PARTS}):
        at["pal", n] = put(struct.pack("<512H", *(five(c & 15) << 10 | five(c >> 4 & 15) << 5 | five(c >> 8 & 15) for c in struct.unpack(">512H", res[n][:1024]))))
    keys, ptrs, pitches = [], [], []
    for r, note in sorted(used):
        if r not in res: continue
        d = res[r]; length, loop = (2 * x for x in struct.unpack(">HH", d[:4]))
        x = np.frombuffer(d[8:8 + length + loop], np.int8).astype(float)
        rate = RATE
        if PLAIN: # each at the lowest rate that has all there is to hear of it
            power = np.cumsum(np.abs(np.fft.rfft(x)) ** 2); top = np.searchsorted(power, power[-1] * .995) * their_rate(note) / len(x)
            rate = min(max(top * 2.2, 3000), RATE)
        n = max(1, round(len(x) * rate / their_rate(note)))
        y = np.interp(np.arange(n) * len(x) / n, np.arange(len(x)), x)
        again = round(length * n / len(x)) if loop else None
        if not loop:
            loud = np.flatnonzero(np.abs(y) >= 1.5); y = y[:loud[-1] + 1 if len(loud) else 1] # without the silence behind it
        key = (y.tobytes(), again); pitches.append(round(rate * 4096 / 32000))
        if key not in made:
            s, where = stream(y, again, brr); n = made[key] = put(s)
            blob.extend(b"\0" if where is None else b"\xff" + (0xC00000 + START + n + where).to_bytes(3, "little"))
        keys.append(r << 8 | note); ptrs.append(far(made[key]))
    words = lambda name, v: inc.append(f"{name}:\n" + "\n".join("    .word " + ", ".join(f"${x & 65535:04X}" for x in v[i:i + 16]) for i in range(0, len(v), 16)))
    far_words = (lambda name, v: inc.append(f"{name} = {far(in_bank(lambda _: struct.pack(f'<{len(v)}H', *(x & 65535 for x in v))))}")) if PLAIN else words # the program has no room for them
    far_words("kx", [min(max((x * W * 2 + 320) // 640, -W * 4), W * 4) for x in range(-1024, 2048)])
    far_words("ky", [min(max((y * H * 2 + 200) // 400, -H * 4), H * 4) for y in range(-1024, 2048)])
    far_words("inverse", [0, 32767] + [32768 // n for n in range(2, 1300)])
    if PLAIN: # the shapes get what the rest leaves
        blob.extend(bytes(-len(blob) % 2)); blob.extend(bytes(0x10000 - bank(len(blob)) if bank(len(blob)) + 16 * W * 4 > 0x10000 else 0))
        inc.append(f"plain_tiles = {far(put(ready.plain_tiles()))}")
        segment = [{False: p[2], True: G.actors(res, p)} for p in G.PARTS]; draws = [bake.draws(res[p[1]]) for p in G.PARTS]
        key_at = {(i, d[0]): (segment[i][d[2]], d[3], d[4], d[5]) for i in range(len(draws)) for d in draws[i]}
        uses = {}
        for part, where, x, y, size, stretch, n in (lambda codes: shapes.uses_of(OUT, sys.argv[3], codes) + shapes.wandering(OUT, sys.argv[3], codes))([res[p[1]] for p in G.PARTS]): uses.setdefault(key_at[part, where], {}).setdefault((x, y, size), []).append((stretch, n))
        rooms = {k: True for k in key_at.values()}
        for (i, d) in ((i, d) for i in range(len(draws)) for d in draws[i]): rooms[key_at[i, d[0]]] &= d[6]
        rooms = {k for k, v in rooms.items() if v}
        room = shapes.Room(blob, START, 4 << 20, 0x10000)
        code_at = [room.take(len(script.translate(res[p[1]], {d[0]: (0, 0) for d in draws[i]})(0))) for i, p in enumerate(G.PARTS)]
        baker = bake.Baker(W, H); items, lines_of = shapes.choose(ready, baker, res, set(key_at.values()), rooms, uses, room.left()); spare = 0
        while True: # the fewer polygons stay, the more room there is
            done, known = shapes.fill(ready, items, lines_of, room.left() - spare); stay = {}
            for k, h in done.items():
                if h[0] == "live": stay.setdefault(k[0], set()).add(k[1])
            stay = {n: baker.only(res[n], sorted(v)) for n, v in stay.items()}; need = sum(len(d) for d, _ in stay.values()) + 4000
            if need <= spare: break
            spare = need + 2000
        stay_at = {n: room.take(len(d)) for n, (d, _) in stay.items()}
        for n, (d, _) in stay.items(): room.put(stay_at[n], d)
        record, table = shapes.lay(ready, room, done, known, lambda k: ready.live(baker.extent(res[k[0]], k[1]), 0xC00000 + stay_at[k[0]], stay[k[0]][1][k[1]]))
        for i, p in enumerate(G.PARTS):
            room.put(code_at[i], script.translate(res[p[1]], {d[0]: (0xC00000 + table.get(key_at[i, d[0]], record[key_at[i, d[0]]]), key_at[i, d[0]] in table) for d in draws[i]})((code_at[i]) & 0xFFFF)); at["code", i] = code_at[i] - START
        (OUT / "script.inc").write_text("        .addr   " + ", ".join(script.FAST) + "\n")
        count = lambda k: sum(h[0] == k for h in done.values())
        print(f"shapes: {count('place')} ready in place, {count('tiles')} for {sum(len(h[2]) for h in done.values() if h[0] == 'tiles')} ways to lie, {count('lines')} as lines, {count('live')} drawn while playing, {sum(map(len, known.values()))} known places of {len(known)}; {sum(len(d) for d, _ in stay.values())} bytes of polygons, {room.left()} bytes left")
    inc.append("parts:")
    for i, (a, b, c, d) in enumerate(G.PARTS):
        inc.append("    .dword " + ", ".join(far(at[x]) for x in ((("pal", a), ("code", i), ("code", i), ("code", i)) if PLAIN else (("pal", a), b, c, G.actors(res, (a, b, c, d))))))
    words("sound_keys", keys); PLAIN and words("sound_pitch", pitches); inc.append(f"SOUNDS = {len(keys)}")
    inc.append("sound_at:\n" + "\n".join(f"    .dword {p}" for p in ptrs))
    if PLAIN: # tiles, the left pixel in the highest bit
        words("word_of", [x // 8 * 2 for x in range(W)])
        words("tile_of", [x // 8 * 32 for x in range(W)])
        words("keep_left", [(0xFF00 >> (x & 7) & 255) * 257 for x in range(W)])
        words("keep_right", [(0x7F >> (x & 7)) * 257 for x in range(W)])
    else:
        words("word_of", [x // 4 * 2 for x in range(W)])
        words("keep_left", [(0, 0xF, 0xFF, 0xFFF)[x & 3] for x in range(W)])
        words("keep_right", [(0xFFF0, 0xFF00, 0xF000, 0)[x & 3] for x in range(W)])
    runs = re.findall(r"\{(\d+),(\d+)\}", Path(sys.argv[3]).read_text())
    words("replay", [int(v) for r in runs for v in r] + [0, 0])
    (OUT / "data.inc").write_text("; written by consoles/snes/pack.py\n" + "\n".join(inc) + "\n")
    (OUT / "data.bin").write_bytes(blob)
    (OUT / "spc.bin").write_bytes(spc.assemble(spc.PROGRAM, 0x200))
    print(f"{len(keys)} sounds, {len(blob)} bytes of data")
    assert START + len(blob) <= 4 << 20, "too large for the cartridge"


main()
