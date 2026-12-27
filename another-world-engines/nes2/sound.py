"""The game's recordings for the NES: four square waves (two of the console's, two of the MMC5) and one noise, changed 60 times a second.

A sound is 3 bytes for each sixtieth: the tone's period; its three high bits, and four of the noise's pitch from bit 3 on; the tone's
loudness in the high half, the noise's in the low one. The last one has 128 in its second byte: the end, or 192: again, or 160: again as long as the original would have played it.
"""
import importlib.util
from pathlib import Path

spec = importlib.util.spec_from_file_location("sms_sound", Path(__file__).resolve().parent.parent / "sms/sound.py"); S = importlib.util.module_from_spec(spec); spec.loader.exec_module(S)

NOISE = 1.5                             # the console's noise is that much quieter than its square waves


def loud(attenuation, gain=1): return 0 if attenuation == 15 else min(15, max(1, round(15 * gain * 10 ** (-attenuation / 10))))


def convert(samples, rate, loop):
    d = S.convert(samples, rate, loop); out = bytearray()        # its periods are of the same clock: 1.79 MHz / 16
    for i in range(0, len(d) - 3, 3):
        period = max(8, (d[i] | (d[i + 1] & 3) << 8) - 1); pitch = (4, 7, 11, 11)[d[i + 1] >> 2 & 3]
        out += bytes([period & 255, period >> 8 | pitch << 3, loud(d[i + 1] >> 4) << 4 | loud(d[i + 2], NOISE)])
    return bytes(out) + bytes([0, 192 if loop else 160 if long(samples, rate, loop) else 128, 0])


def long(samples, rate, loop):
    """The music: tracks of eight seconds that the game starts again every 400 ticks. When it runs slowly that is later than they end, so
    they are played on from the start until 400 ticks have gone by, and the same one started again goes on where it is."""
    return not loop and len(samples) / rate > 7
