"""NES v3: demo music and sounds, written for the chip; built with audio.py's parts.
which(resource, note, names) tells what the scripts mean by a number. Songs are 0 to 127, sounds 128 and on.
Note: full-game stage 2-6 and ending music/effects have been removed from this public demo repository."""
import math, random
import audio
from audio import CHORDS, NAMES, coded, drums, fade, hertz, number, period, plucked, stream, tones, tune, walking
CHORDS.update({"F": "F A C", "Am": "A C E", "Em": "E G B", "E": "E G# B", "Cm": "C Eb G", "Eb": "Eb G Bb", "Fm": "F Ab C", "Csus": "C F G", "Dsus": "D G A"})
r_ = lambda n: (None, n); I = lambda n: ("i", n)


def beats(text, times=1):
    """triangle: notes of a line, two rows each; - is silence"""
    return [I("beat")] + [(None if n == "-" else number(n), 2) for n in text.split()] * times


def songs():
    """name: (sixtieths a row, repeated?, [melody, bass, chord, chord, drums])"""
    s = audio.songs(); out = {k: s[k] for k in ("TITLE", "PLAIN", "DEATH", "SAFE", "DANGER", "CHARGE")}
    out["VALLEY"] = s["PLAIN"]
    out["CRACK"] = (8, True, [tune("r:24 F#5:2 r:6 | r:32 | r:12 G5:2 r:18 | r:24 D#5:2 r:6", "stab"), [I("long"), (number("D2"), 48), (number("C2"), 16), (number("D2"), 48), (number("Bb1"), 16)], [I("pad"), (number("A3"), 64), (number("Bb3"), 64)], [I("pad"), r_(16), (number("Eb3"), 48), r_(16), (number("E3"), 48)], drums("....s........s..", 8)])
    out["CHASE"] = (5, True, [tune("D5:6 C5:2 A4:4 C5:4 | D5:6 F5:2 E5:4 C5:4 | D5:6 C5:2 A4:4 F4:4 | G4:4 A4:4 Bb4:4 A4:4 | A4:4 D5:4 F5:4 A5:4 | G5:6 F5:2 D5:8 | Eb5:4 D5:4 C5:4 Bb4:4 | A4:4 Bb4:4 A4:4 C#5:4"),
        beats("D2 D2 F2 D2 D2 Eb2 D2 C2 " * 7 + "D2 D2 F2 F2 G2 G2 A2 A2"), [I("stab")] + [(number("D4"), 3), (number("D4"), 3), (number("D4"), 2)] * 16, [I("stab")] + ([(number("A4"), 3), (number("A4"), 3), (number("G4"), 2)] * 3 + [(number("Ab4"), 3), (number("Ab4"), 3), (number("G4"), 2)]) * 4, drums("d.hhn.hd.hdhn.hh", 8)])
    out["DUSK"] = s["TITLE"]
    return out


def effects():
    out = audio.effects(); r = random.Random(11); sin = math.sin; pi = math.pi
    def go(name, n, sq=None, no=None, tr=None):
        f = []
        for i in range(n):
            a, b, c = (g(i) if g else None for g in (sq, no, tr)); a = (max(28, min(12000, a[0])), max(0, min(15, round(a[1]))), a[2]) if a else None; b = (max(0, min(15, round(b[0]))), max(0, min(15, round(b[1])))) if b else None; f.append((a, b, max(28, c) if c else None))
        out[name] = f
    go("SCREECH", 62, lambda i: (480 + 640 * math.exp(-((i - 17) / 12) ** 2) - 3 * i + (90 if i % 3 == 0 else 0), 15 * min(1, i / 3) * math.exp(-max(0, i - 24) / 14), i % 2), lambda i: (12 - i // 20, 7 * math.exp(-i / 18)))
    go("SNAP", 11, None, lambda i: (11 - i, 15 * math.exp(-i / 3)), lambda i: 160 * .7 ** i if i < 4 else None)
    go("GRIP", 20, None, lambda i: (6 if i < 6 else 10, 11 * math.exp(-i / 3) + 4 * math.exp(-((i - 13) / 3) ** 2)), lambda i: 130 * .8 ** i if i < 7 else None)
    go("STING", 100, lambda i: ((147, 156, 220)[i // 2 % 3], 13 * math.exp(-i / 32), 1), lambda i: (1, 9 * math.exp(-i / 8)), lambda i: 73.4 if i < 70 else None)
    go("FLAP", 16, None, lambda i: (3, 9 * sin(pi * i / 16) ** 2))
    go("CRY", 46, lambda i: (900 + 480 * sin(pi * min(i / 30, 1)) - 8 * i, 13 * min(1, i / 2) * math.exp(-max(0, i - 16) / 11), 1 if i % 4 < 2 else 0))
    go("SIPHON", 62, lambda i: (140 * 2 ** (i / 23) * (1.5 if i % 4 > 1 else 1), min(12, 2 + i / 5), i % 4 // 2), lambda i: (13, 3 if i % 4 < 2 else 0))
    go("SHOT", 34, lambda i: (2600 * .84 ** i + 70, 15 * math.exp(-i / 10), 2), lambda i: (12 - i / 4, 14 * math.exp(-i / 6)), lambda i: 95 * .93 ** i if i < 24 else None)
    go("CLICK", 5, None, lambda i: (13, (9, 3, 0, 6, 2)[i]))
    go("CRASH", 74, None, lambda i: ((2, 3, 5, 2)[i // 3 % 4], 15 * math.exp(-i / 24) * (.65 + .35 * r.random())), lambda i: 62 * .985 ** i if i < 44 else None)
    go("ALARM", 46, lambda i: (620 if i < 24 else 465, 9, 2))
    go("ZAP", 14, lambda i: (3100 * .78 ** i + 220, 14 * math.exp(-i / 5), 2), lambda i: (14, 8 * math.exp(-i / 3)))
    return out


EFFECTS = "STEP LAND STOMP JUMP RUSTLE SNORT BELLOW SCREECH SNAP SHATTER GRIP STING FLAP CRY SIPHON SHOT CLICK CRASH ALARM ZAP".split()
ORDER = dict(enumerate(EFFECTS, 47)) | dict(enumerate("VALLEY CRACK CHASE DUSK".split(), 75))


def which(res, note, names):
    n = ORDER.get(res)
    if n is None:
        return names.get("S_CLICK", 0) + 128
    return names["M_" + n] if "M_" + n in names else names["S_" + n] + 128


def bank(base):
    """(songs, sounds, {name: number}, addresses of songs, of sounds, of instruments, kinds of those)"""
    audio.INSTRUMENTS.update({"bell": ([12, 10, 9, 8, 7, 6, 5, 5, 4, 4, 3, 3, 3, 2, 2, 2, 2, 1, 1, 1, 1, 1, 0], 2, 0), "drip": ([7, 4, 2, 1, 0], 2, 0)}); audio.INUM.update({k: i for i, k in enumerate(audio.INSTRUMENTS)})
    a, b, names = bytearray(), bytearray(), {}; put = lambda to, d: (base + len(to), to.extend(d))[0]; ins = [put(a, bytes(e) + b"\xFF") for e, _, _ in audio.INSTRUMENTS.values()]; kinds = [d << 6 | v for _, d, v in audio.INSTRUMENTS.values()]; at, known = [], {}
    for i, (name, (speed, repeat, tracks)) in enumerate(songs().items()):
        s = [stream(t, k == 1, repeat) for k, t in enumerate(tracks)]; n = [v for _, v in s]; whole = max(n); assert all(whole % v == 0 if repeat else v == whole for v in n), (name, n)
        for d, _ in s:
            if d not in known: known[d] = put(a, d)
        at.append(put(a, bytes([speed]) + b"".join(known[d].to_bytes(2, "little") for d, _ in s))); names["M_" + name] = i
    fx = []
    for i, (name, f) in enumerate(effects().items()): fx.append(put(b, coded(f))); names["S_" + name] = i
    return bytes(a), bytes(b), names, at, fx, ins, kinds


if __name__ == "__main__": a, b, n, at, fx, *_ = bank(0x8000); print(len(a), "bytes of music,", len(at), "songs;", len(b), "bytes of sounds,", len(fx))
