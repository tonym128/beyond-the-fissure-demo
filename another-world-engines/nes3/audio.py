"""NES v3: the music, as notes, and the sounds, as what the chip does in each sixtieth of a second. bank(base) gives all of it as bytes, and the names.

Music: melody on the first square wave, bass on the triangle, chords on the cartridge's two square waves, drums on the noise.
Sounds: the second square wave is theirs alone; they borrow the noise and the triangle for as long as they need them."""
import math, random
NAMES = {n: i for i, n in enumerate("C C# D D# E F F# G G# A A# B".split())} | {"Bb": 10, "Eb": 3, "Ab": 8}
CLOCK = 1789773
hertz = lambda i: 55 * 2 ** (i / 12)                       # number 0 is A1, the lowest a square wave can do
period = lambda f: max(8, min(2047, round(CLOCK / 16 / f) - 1))


def number(n): return NAMES[n[:-1]] + 12 * int(n[-1]) - 21


# name: how loud in each sixtieth, the last one is held; duty (0 to 3: 1/8, 1/4, 1/2, 3/4); trembling
INSTRUMENTS = {"lead": ([11, 13, 13, 12, 11, 10, 10, 9, 9, 9, 8], 2, 1), "soft": ([5, 9, 11, 11, 10, 10, 9, 9, 8], 1, 1), "pluck": ([7, 7, 6, 5, 5, 4, 4, 3, 3, 3, 2, 2, 2, 1, 1, 1, 0], 1, 0),
               "echo": ([3, 3, 3, 2, 2, 2, 1, 1, 1, 1, 0], 1, 0), "pad": ([1, 1, 2, 2, 3, 3, 4, 4, 5], 2, 0), "stab": ([9, 8, 6, 5, 4, 3, 2, 1, 0], 0, 0),
               "bass": ([15] * 14 + [0], 0, 0), "long": ([15], 0, 0), "beat": ([15] * 5 + [0], 0, 0),
               # drums: the note is the noise's pitch, 0 to 15, low to high
               "shaker": ([1, 2, 1, 0], 0, 0), "hat": ([3, 1, 0], 0, 0), "drum": ([7, 5, 3, 2, 1, 0], 0, 0), "snare": ([7, 6, 4, 3, 2, 1, 1, 0], 0, 0)}
INUM = {k: i for i, k in enumerate(INSTRUMENTS)}
CHORDS = {"D": "D F# A", "C": "C E G", "G": "G B D", "A": "A C# E", "Bm": "B D F#", "Dm": "D F A", "Bb": "Bb D F", "Gm": "G Bb D"}


def tones(chord, low):
    """The chord's three notes, the first one in the octave that begins at `low`, the others above it."""
    a, b, c = (NAMES[x] for x in CHORDS[chord].split()); base = number(low); a = base + (a - base - 9) % 12
    return a, a + (b - a - 9) % 12, a + (c - a - 9) % 12


def tune(text, ins="lead"): return [("i", ins)] + [(None if n == "r" else number(n), int(l)) for n, l in (w.split(":") for w in text.replace("|", " ").split())]
def walking(chords):                       # bass: root, root, fifth, octave
    out = [("i", "bass")]
    for c in chords: a, _, f = tones(c, "E2"); out += [(a, 3), (None, 1), (a, 2), (f, 2), (a + 12, 4), (f, 4)]
    return out
def plucked(chords, ins="pluck", late=0):
    out = [("i", ins)] + ([(None, late)] if late else [])
    for c in chords: a, b, f = tones(c, "A3"); out += [(n, 2) for n in (a, f, b + 12, f, a + 12, f, b + 12, f)]
    if late: out[-2:] = [(out[-2][0], 4 - late)]            # as long as the others all the same
    return out
def drums(bar, times):
    """One letter a row: s shaker, h hat, d deep drum, n snare, . nothing"""
    kind = {"s": ("shaker", 13), "h": ("hat", 14), "d": ("drum", 2), "n": ("snare", 8)}; out = []
    for ch in bar.replace(" ", "") * times: out += [("i", kind[ch][0]), (15 - kind[ch][1], 1)] if ch != "." else [(None, 1)]
    return out


def songs():
    a, b = "D D C C G G D A".split(), "Bm Bm G G D D A A".split(); t = "Dm Bb C A Dm Bb Gm A".split()
    return {
        "TITLE": (9, True, [tune("D4:8 F4:4 A4:4 | Bb4:6 A4:2 F4:8 | G4:4 A4:4 C5:8 | A4:12 r:4 | D5:8 A4:4 F4:4 | Bb4:8 D5:8 | C5:4 Bb4:4 G4:8 | A4:14 r:2", "soft"),
                            [("i", "long")] + [(tones(c, "A1")[0], 16) for c in t], plucked(t), plucked(t, "echo", 3), [(None, 64), (None, 64)]]),
        # out on the plain: open, moving along with him
        "PLAIN": (7, True, [tune("A4:6 F#4:2 E4:2 F#4:2 D4:4 | r:4 A4:2 B4:2 D5:6 B4:2 | C5:6 B4:2 G4:4 E4:4 | G4:4 D4:4 E4:8 | B4:6 A4:2 G4:4 B4:4 | D5:8 B4:4 G4:4 | A4:12 F#4:4 | E4:8 r:8 |"
                                 "F#5:4 E5:2 D5:2 B4:8 | r:4 B4:2 D5:2 E5:8 | D5:6 B4:2 G4:8 | r:8 A4:4 B4:4 | A4:6 F#4:2 D4:8 | r:4 E4:2 F#4:2 A4:8 | B4:4 A4:4 E4:8 | r:16"),
                            walking(a + b), plucked(a + b), plucked(a + b, "echo", 3), drums("d.s.h.s. s.d.h.ss", 16)]),
        # the clearing: a heart that beats, two notes that rub
        "DANGER": (9, True, [tune("r:24 A5:8 | r:16 | Bb5:6 A5:10 | r:24 D5:8 | r:16 | Eb5:6 D5:10", "soft"),
                             [("i", "beat")] + [(number("D2"), 2), (number("D2"), 2), (None, 12)] * 8, [("i", "pad"), (number("D3"), 64), (number("D3"), 64)], [("i", "pad"), (None, 16), (number("Eb3"), 16)] * 4,
                             drums("....s....... s...", 8)]),
        # it comes
        "CHARGE": (5, True, [tune("D5:4 Eb5:4 D5:4 C5:4 | D5:4 F5:4 Eb5:4 D5:4 | D5:4 Eb5:4 D5:4 C5:4 | A4:4 Bb4:4 C5:4 C#5:4"),
                             [("i", "beat")] + [(number(n), 2) for n in "D2 D2 F2 D2 D2 Eb2 D2 C2".split()] * 4, [("i", "stab")] + [(number("D4"), 6), (number("D4"), 6), (number("D4"), 4)] * 4,
                             [("i", "stab")] + [(number("Ab4"), 6), (number("Ab4"), 6), (number("A4"), 4)] * 4, drums("d.h.n.h.d.d.n.hn", 4)]),
        "DEATH": (7, False, [tune("D5:2 C5:2 Bb4:2 A4:2 G4:2 F4:2 D4:10"), [("i", "long"), (number("D2"), 8), (number("Bb1"), 4), (number("D2"), 8), (None, 2)], [("i", "pad"), (number("F3"), 8), (number("D3"), 12), (None, 2)], [("i", "pad"), (number("A3"), 8), (number("F3"), 12), (None, 2)], [(None, 22)]]),
        "SAFE": (7, False, [tune("D4:2 F#4:2 A4:2 D5:4 A4:2 D5:12"), [("i", "long"), (number("D2"), 6), (number("G2"), 4), (number("A2"), 2), (number("D2"), 10), (None, 2)], [("i", "pluck"), (number("F#4"), 6), (number("B4"), 4), (number("C#5"), 2), (number("F#4"), 12)],
                            [("i", "pluck"), (number("A4"), 6), (number("G4"), 4), (number("E4"), 2), (number("A4"), 12)], [(None, 24)]])}


def stream(track, triangle, repeat):
    out, long_, total = bytearray(), None, 0
    for a, b in track:
        if a == "i": out.append(0xC0 + INUM[b]); continue
        if b == 0: continue
        code = 0x7E if a is None else a + (12 if triangle else 0); total += b
        while b:                                     # at most 64 rows at a time; 7D: the same goes on
            part = min(b, 64); b -= part
            if part != long_: out.append(0x7F + part); long_ = part
            out.append(code); code = 0x7D
    return bytes(out) + (b"\xFF" if repeat else b"\xFE"), total


# --- sounds: for each sixtieth (square: hertz, loudness, duty), (noise: pitch 0 low to 15 high, loudness), (triangle: hertz), or None -------------------------
def fade(i, n, top, power=1.0): return max(0, round(top * (1 - i / n) ** power))


def effects():
    r = random.Random(7); out = {}
    out["STEP"] = [(None, (3, v), None) for v in (5, 3, 1)]
    out["JUMP"] = [((115 + 9 * i, fade(i, 9, 6), 2) if i < 8 else None, (6 + i // 2, round(6 * math.sin(math.pi * (i + 1) / 15))), None) for i in range(14)]
    out["LAND"] = [(None, (2, fade(i, 8, 9, 1.5)), 150 * .72 ** i if i < 5 else None) for i in range(8)]
    out["RUSTLE"] = [(None, (12 + i % 3, round(6 * max(math.exp(-i / 4), .8 * math.exp(-((i - 11) / 3) ** 2)))), None) for i in range(18)]
    puff = lambda i: max(math.exp(-((i - 6) / 3.6) ** 2), math.exp(-((i - 21) / 6) ** 2))
    out["SNORT"] = [((66 + 5 * (i % 3), round(9 * puff(i)), 0), (7 - i % 2, round(11 * puff(i) * (1 if i % 4 < 2 else .6))), None) for i in range(33)]
    out["STOMP"] = [(None, (1, fade(i, 12, 13, 1.4)), 130 * .78 ** i if i < 8 else None) for i in range(12)]
    out["BELLOW"] = []
    for i in range(84):
        t = i / 60; f = (76 + 62 * math.sin(math.pi * min(t / 1.15, 1)) ** 1.3) * (1 + r.uniform(-.045, .045)); e = min(1, t * 9) * min(1, (1.4 - t) * 3)
        out["BELLOW"].append(((f * (1 if i % 4 < 3 else 1.06), round(15 * e), 1 if i % 6 < 3 else 0), (5 + (i // 2) % 2, round(6 * e)), f if t < 1.2 else None))
    chips = sorted((r.randrange(2, 50), r.uniform(1500, 5200)) for _ in range(17)); out["SHATTER"] = []
    for i in range(62):
        ring = [(i - s, f) for s, f in chips if 0 <= i - s < 6]; s = (ring[-1][1], max(1, round((10 - 1.5 * ring[-1][0]) * (1 - i / 90))), 2) if ring else None
        out["SHATTER"].append((s, (13 - i // 9, fade(i, 40, 13, 1.6)) if i < 40 else None, 120 * .85 ** i if i < 9 else None))
    out["START"] = [((587 if i < 6 else 880, fade(i, 26, 9), 1), None, None) for i in range(26)]
    return out


def coded(frames):
    out = bytearray()
    for s, n, t in frames:
        s, n = s if s and s[1] else None, n if n and n[1] else None; out.append(bool(s) | bool(n) << 1 | bool(t) << 2)
        if s: p = period(s[0]); out += bytes([s[2] << 6 | 0x30 | s[1], p & 255, p >> 8])
        if n: out += bytes([0x30 | n[1], 15 - n[0]])
        if t: p = period(2 * t); out += bytes([p & 255, p >> 8])
    return bytes(out) + b"\x80"


def bank(base):
    """(bytes, {name: number of the song or sound}, [addresses of songs], [of sounds], instruments' addresses, kinds)"""
    data = bytearray(); put = lambda b: (base + len(data), data.extend(b))[0]; names = {}
    ins = [put(bytes(e) + b"\xFF") for e, _, _ in INSTRUMENTS.values()]; kinds = [d << 6 | 0x30 | v for _, d, v in INSTRUMENTS.values()]
    kinds = [d << 6 | v for _, d, v in INSTRUMENTS.values()]; at = []
    for i, (name, (speed, repeat, tracks)) in enumerate(songs().items()):
        s = [stream(t, k == 1, repeat) for k, t in enumerate(tracks)]; lengths = {n for _, n in s}; assert len(lengths) == 1, (name, [n for _, n in s])
        where = [put(b) for b, _ in s]; at.append(put(bytes([speed]) + b"".join(w.to_bytes(2, "little") for w in where))); names["M_" + name] = i; print(f"{name}: {lengths.pop() * speed / 60:.1f} seconds")
    fx = []
    for i, (name, f) in enumerate(effects().items()): fx.append(put(coded(f))); names["S_" + name] = i
    return bytes(data), names, at, fx, ins, kinds


if __name__ == "__main__": print(len(bank(0x8000)[0]), "bytes")
