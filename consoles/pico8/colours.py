"""The game's palettes in the colours PICO-8 has: 16 of its 32 at a time, whichever we like."""
import struct
import numpy as np

HEX = ("000000 1D2B53 7E2553 008751 AB5236 5F574F C2C3C7 FFF1E8 FF004D FFA300 FFEC27 00E436 29ADFF 83769C FF77A8 FFCCAA "
       "291814 111D35 422136 125359 742F29 49333B A28879 F3EF7D BE1250 FF6C24 A8E72E 00B543 065AB5 754665 FF6E59 FF9D81").split()


def lab(rgb):
    """Oklab: distances in it are about as large as they look."""
    c = np.asarray(rgb, float) / 255
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    m = np.cbrt(c @ np.array([[0.4122214708, 0.2119034982, 0.0883024619], [0.5363325363, 0.6806995451, 0.2817188376], [0.0514459929, 0.1073969566, 0.6299787005]]))
    return m @ np.array([[0.2104542553, 1.9779984951, 0.0259040371], [0.7936177850, -2.4285922050, 0.7827717662], [-0.0040720468, 0.4505937099, -0.8086757660]])


HUE = np.array([1, 2, 2]) # counts for more than lightness: a cyan light must not come out grey
THEIRS = lab([[int(h[i:i + 2], 16) for i in (0, 2, 4)] for h in HEX]) * HUE


def fit(rgb):
    """The nearest colours, but two that can be told apart in the game should be here too: a wall must not vanish into another."""
    want = lab(rgb) * HUE; near = ((want[:, None] - THEIRS[None]) ** 2).sum(2)
    apart = np.sqrt(((want[:, None] - want[None]) ** 2).sum(2)); theirs = np.sqrt(((THEIRS[:, None] - THEIRS[None]) ** 2).sum(2))
    pick = near.argmin(1)
    cost = lambda i, k: near[i, k] + sum(0.03 * max(0.0, min(apart[i, j], 0.08) - theirs[k, pick[j]]) for j in range(16) if j != i)
    for _ in range(8):
        before = pick.copy()
        for i in range(16):
            if want[i, 0] < 1e-6: pick[i] = 0; continue # black stays black
            pick[i] = min(range(32), key=lambda k: cost(i, k))
        if (before == pick).all(): break
    return pick


def palettes(data):
    out = b""
    for n in range(32):
        words = struct.unpack(">16H", data[n * 32:n * 32 + 32])
        out += bytes(int(k) if k < 16 else int(k) + 112 for k in fit([[(w >> s & 15) * 17 for s in (8, 4, 0)] for w in words])) # 128 on: the second 16
    return out
