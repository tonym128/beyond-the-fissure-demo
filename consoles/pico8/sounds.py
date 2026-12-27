"""The game's recordings as PICO-8 sound effects: 32 notes at most, each the waveform, pitch and loudness that is closest to that piece of it."""
import struct
import numpy as np
from functools import lru_cache

RATE, NOTE = 22050, 183 # samples; a note lasts so many for each step of the effect's speed
EDGES = np.geomspace(60, 10500, 41)


def wave(kind, hz, n):
    """What the console plays, by its known shapes, at full volume."""
    if kind == 6: # noise, duller when lower
        rng = np.random.default_rng(1); x = rng.uniform(-1, 1, n + 500); k = min(1.0, hz / 2500); y = np.zeros(n + 500); s = 0.0
        for i in range(n + 500): s += (x[i] - s) * k; y[i] = s
        return y[500:] * 0.6 / max(np.sqrt(k), 0.05) * min(1, 0.4 + k)
    t = np.arange(n) * hz / RATE; p = t % 1
    if kind == 0: return (1 - np.abs(4 * p - 2)) * 0.5
    if kind == 1: return np.where(p < 0.875, 2 * p / 0.875 - 1, 2 * (1 - p) / 0.125 - 1) * 0.5
    if kind == 2: return (p - np.floor(p + 0.5)) * 0.65
    if kind == 3: return np.where(p < 0.5, 0.25, -0.25)
    if kind == 4: return np.where(p < 0.3125, 0.25, -0.25)
    if kind == 5: return np.where(p < 0.5, 3 - np.abs(24 * p - 6), 1 - np.abs(16 * p - 12)) / 9
    q = (t * 109 / 110) % 1
    return ((2 - np.abs(8 * p - 4)) + (1 - np.abs(4 * q - 2))) / 6


def bands(x):
    """Loudness in 40 bands of pitch."""
    n = 2048; x = np.asarray(x, float)
    if len(x) < n: x = np.pad(x, (0, n - len(x))); part = 1
    k = np.fft.rfftfreq(n, 1 / RATE); power = np.abs(np.fft.rfft(x[:n])) ** 2
    return np.array([power[(k >= a) & (k < b)].sum() if ((k >= a) & (k < b)).any() else np.interp((a + b) / 2, k, power) for a, b in zip(EDGES, EDGES[1:])])


@lru_cache(None)
def templates(length):
    window = np.hanning(length + 2)[1:-1]; made = []
    for kind in range(8):
        for pitch in range(64):
            b = np.sqrt(bands(wave(kind, 65.406 * 2 ** (pitch / 12), length) * window)); made.append((kind, pitch, b))
    return [m[:2] for m in made], np.array([m[2] for m in made])


def effect(x, loop, volume):
    """68 bytes. x: 22050 a second, full scale 1."""
    speed = max(1, int(np.ceil(len(x) / (32 * NOTE)))); step = speed * NOTE
    count = min(32, int(np.ceil(len(x) / step))); piece = min(step, 2048)
    names, shapes = templates(piece); window = np.hanning(piece + 2)[1:-1]
    notes = []
    for i in range(32):
        part = x[i * step:(i + 1) * step] if i < count else x[:0]
        if len(part) < 8 or not np.abs(part).max() > 0.004: notes.append(0); continue
        # a long piece: the average of what is heard over it
        cuts = [part[k:k + piece] for k in range(0, max(1, len(part) - piece // 2), piece)]
        want = np.sqrt(np.mean([bands(np.pad(c, (0, piece - len(c))) * window) for c in cuts], 0)) * volume
        gains = np.arange(1, 8) / 7
        cross = shapes @ want; own = (shapes ** 2).sum(1)
        loss = own[:, None] * gains ** 2 - 2 * cross[:, None] * gains # the rest is the same for all
        best = int(loss.min(1).argmin()); kind, pitch = names[best]
        loud = np.sqrt((want ** 2).sum() / own[best]) # as loud as the piece was, though its pitches differ
        v = int(np.clip(round(loud * 7), 0, 7))
        notes.append(pitch | kind << 6 | v << 9 if v else 0)
    ends = (0, 0)
    if loop is not None: ends = (min(int(loop / step), count - 1), count)
    return struct.pack("<32H", *notes) + bytes([0, min(speed, 255), *ends])


def effects(res, uses):
    """64 effects for a part, and which of them a (sound, note, volume) is."""
    from port_to_original import their_rate
    out, slots, made = b"", {}, {}
    for r, note, volume in uses:
        if r not in res: continue
        d = res[r]; length, loop = (2 * v for v in struct.unpack(">HH", d[:4]))
        x = np.frombuffer(d[8:8 + length + loop], np.int8) / 128.0; rate = their_rate(note)
        n = max(1, round(len(x) * RATE / rate)); y = np.interp(np.arange(n) * len(x) / n, np.arange(len(x)), x)
        if not loop:
            loud = np.flatnonzero(np.abs(y) > 0.012); y = y[:loud[-1] + 1 if len(loud) else 1]
        e = effect(y, length * n / len(x) if loop else None, LOUD * volume / 63)
        if e not in made: made[e] = len(made); out += e
        slots[r, note, volume] = made[e]
    assert len(made) <= 64, len(made)
    return slots, out.ljust(64 * 68, b"\0")


LOUD = 1.0
