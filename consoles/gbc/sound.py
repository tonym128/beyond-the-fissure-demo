"""The game's recordings for the Game Boy's sound chip: a tone and a noise for each, changed 60 times a second.

3 bytes for each sixtieth: 2048 - the frequency's number, 10 bits; the noise's pitch, 2 bits (.. nn pp of the second byte), the tone's
attenuation (its high half); the noise's attenuation, 0 to 15 in steps of 2 decibels. After the last comes a third byte of 255: the end, or
254: again.

What counts as noise is what is left without the notes, all of them: a chord has one that the tone plays, and the others are not hiss. And
loudness changes only when it matters, for the chip starts a voice anew for each change, which crackles.
"""
import numpy as np

RATE, HOP, WINDOW = 22050, 22050 // 60, 1024
BANDS = np.fft.rfftfreq(WINDOW * 2, 1 / RATE)
PITCHES = 55 * 2 ** (np.arange(0, 6.2 * 12, .5) / 12)
PARTS = np.zeros((len(PITCHES), len(BANDS))) # how much each band counts for a pitch: its own and its first overtones
for i, hz in enumerate(PITCHES):
    for k, part in ((1, 1), (2, 1 / 1.3), (3, 1 / 1.6)):
        if hz * k < 9000: b = round(hz * k * WINDOW * 2 / RATE); PARTS[i, max(b - 1, 0):b + 2] = np.maximum(PARTS[i, max(b - 1, 0):b + 2], part)
FULL = 50        # how loud a recording is (its samples' root mean square) that gets the chip's loudest
NOTE = 20        # sixtieths: how long each note of the music's chords is
LOWEST = 128.2   # with 10 bits for the frequency; what is lower plays an octave up


def quieter(level): return np.where(level <= 0, 15, np.clip(np.round(-10 * np.log10(np.maximum(level, 1e-6) / FULL)), 0, 15)).astype(int)


def steady(steps, much):
    """The same, but it stays where it is until it is off by `much`; silence is taken at once."""
    out, now = [], 99
    for s in steps:
        if abs(s - now) >= much or (s == 15) != (now == 15): now = s
        out.append(now)
    return out


def around(a, n, loop):
    """The mean of n values about each."""
    if n < 2: return a
    p = np.pad(a, n // 2, "wrap" if loop else "edge"); return np.convolve(p, np.ones(n // 2 * 2 + 1) / (n // 2 * 2 + 1), "valid")


def convert(samples, rate, loop):
    n = max(1, round(len(samples) * RATE / rate)); x = np.interp(np.arange(n) * len(samples) / n, np.arange(len(samples)), samples)
    if loop: count = max(1, round(n / HOP)); x = np.interp(np.linspace(0, n, count * HOP, endpoint=False), np.arange(n), x)
    else: count = -(-n // HOP); x = np.append(x, np.zeros(count * HOP - n))
    bed = count > 240                                                           # music, or the wind of a place: the script starts it again and again
    pad = WINDOW
    wide = np.pad(x, pad, "wrap") if loop and len(x) >= pad else np.tile(x, 2 + 3 * pad // len(x)) if loop else np.pad(x, pad)
    at = [i * HOP if loop and len(x) < pad else pad + i * HOP + HOP // 2 - WINDOW // 2 for i in range(count)]
    power = np.abs(np.fft.rfft(np.stack([wide[a:a + WINDOW] for a in at]) * np.hanning(WINDOW), WINDOW * 2)) ** 2; power[:, BANDS < 45] = 0
    total = power.sum(1) + 1e-9; level = around(np.sqrt((x.reshape(count, HOP) ** 2).mean(1)), 1 if count < 20 else 3, loop)
    # notes stand out from what is around them
    near = np.lib.stride_tricks.sliding_window_view(np.pad(power, ((0, 0), (24, 24)), "edge"), 49, 1); notes = power > 8 * np.median(near, 2) + 1e-9
    for k in (1, 2): notes = notes | np.roll(notes, 1, 1) | np.roll(notes, -1, 1)
    hiss = (power * ~notes).sum(1) / total
    if bed: hiss = np.full(count, (hiss * total).sum() / total.sum())
    hiss[hiss < (.35 if bed else .2)] = 0
    shares = np.sqrt(power) @ PARTS.T if bed else power @ PARTS.T; shares /= shares.max(1, keepdims=True) + 1e-9
    if bed: shares = np.stack([around(s, 15, loop) for s in shares.T], 1); level = around(level, 9, loop)
    pitch, before = [], None
    for s in shares:
        k = int(s.argmax())
        if before is not None and s[before] > s[k] * (.7 if bed else .87): k = before # a note is held as long as it is among the loudest
        pitch.append(k); before = k
    if bed: # its chord, one note after the other
        for i in range(0, count, NOTE):
            p = power[max(i - 8, 0):i + NOTE + 8].mean(0); now = []
            for _ in range(4):
                k = int(p.argmax())
                if now and p[k] < now[0][1] * .2: break
                now.append((k, p[k])); p[max(k - 5, 0):k + 6] = 0
            hz = sorted({int(np.abs(np.log2(PITCHES / max(BANDS[k], 55))).argmin()) for k, _ in now}); pitch[i:i + NOTE] = [hz[i // NOTE % len(hz)]] * min(NOTE, count - i)
    tone = level * np.sqrt(1 - hiss); noise = level * np.sqrt(hiss) * (.35 if bed else 1); tone[hiss > .85] = 0
    middle = (power * BANDS).sum(1) / total; middle = np.full(count, np.median(middle)) if bed else middle
    tones, noises = steady(quieter(tone), 2 if bed else 1), steady(quieter(noise), 3 if bed else 2); out = bytearray()
    for i in range(count):
        hz = PITCHES[pitch[i]]
        while hz < LOWEST: hz *= 2
        period = int(np.clip(round(131072 / hz), 1, 1023))
        out += bytes([period & 255, period >> 8 | (0 if middle[i] > 3500 else 1 if middle[i] > 1600 else 2) << 2 | tones[i] << 4, noises[i]])
    if not loop:
        while len(out) > 3 and out[-2] >> 4 == 15 and out[-1] == 15: del out[-3:]
    return bytes(out) + bytes([0, 0, 254 if loop else 255])
