"""The game's recordings for the console's sound chip: three square waves and a noise, changed 60 times a second.

A sound is 3 bytes for each sixtieth: the tone's period, 10 bits; the noise's pitch, 2 bits (.. nn pp of the second byte), the tone's
attenuation (its high half); the noise's attenuation, 0 to 15. After the last comes a third byte of 255: the end, or 254: again.
"""
import numpy as np

CLOCK, RATE, HOP = 3579545 / 32, 22050, 22050 // 60
WINDOW = 1024
BANDS = np.fft.rfftfreq(WINDOW, 1 / RATE)
PITCHES = np.geomspace(110, 4000, 125)
PARTS = np.zeros((len(PITCHES), len(BANDS))) # how much each band counts for a pitch: its own and its first overtones
for i, hz in enumerate(PITCHES):
    for k, part in ((1, 1), (2, 1 / 1.3), (3, 1 / 1.6)):
        if hz * k < 9000: b = round(hz * k * WINDOW / RATE); PARTS[i, max(b - 1, 0):b + 2] += part
FULL = 50 # how loud a recording is (its samples' root mean square) that gets the chip's loudest


def quieter(level):
    """In the chip's steps of 2 decibels; 15 is silence."""
    return 15 if level <= 0 else int(min(max(round(-10 * np.log10(level / FULL)), 0), 15))


def convert(samples, rate, loop):
    n = max(1, round(len(samples) * RATE / rate)); x = np.interp(np.arange(n) * len(samples) / n, np.arange(len(samples)), samples)
    if loop: count = max(1, round(n / HOP)); x = np.interp(np.linspace(0, n, count * HOP, endpoint=False), np.arange(n), x)
    else: count = -(-n // HOP); x = np.append(x, np.zeros(count * HOP - n))
    around = np.concatenate([x[-WINDOW:] if loop else np.zeros(WINDOW), x, x[:WINDOW] if loop else np.zeros(WINDOW)]) if len(x) >= WINDOW or not loop else np.tile(x, 2 + 3 * WINDOW // len(x))
    out, before = bytearray(), 0; window = np.hanning(WINDOW)
    for i in range(count):
        level = np.sqrt((x[i * HOP:(i + 1) * HOP] ** 2).mean()); at = WINDOW + i * HOP + HOP // 2 - WINDOW // 2
        if len(x) < WINDOW and loop: at = i * HOP
        power = np.abs(np.fft.rfft(around[at:at + WINDOW] * window)) ** 2; power[BANDS < 60] = 0; total = power.sum() + 1e-9
        # the pitch whose own and first few overtones hold the most
        shares = PARTS @ power / total
        if before: shares[np.abs(np.log2(PITCHES / before)) < .04] *= 1.1
        best, share = PITCHES[shares.argmax()], shares.max()
        share = min(share, 1); before = best
        tone, noise = (level, 0) if share > .75 else (0, level) if share < .25 else (level * share ** .5, level * (1 - share) ** .5)
        middle = (power * BANDS).sum() / total; pitch = 0 if middle > 3500 else 1 if middle > 1600 else 2
        period = int(min(max(round(CLOCK / best), 1), 1023)) if best else 1023
        out += bytes([period & 255, period >> 8 | pitch << 2 | quieter(tone) << 4, quieter(noise)])
    if not loop:
        while len(out) > 3 and out[-2] >> 4 == 15 and out[-1] == 15: del out[-3:]
    return bytes(out) + bytes([0, 0, 254 if loop else 255])
