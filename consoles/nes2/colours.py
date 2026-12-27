"""The NES's colours for a scene: one that all tiles share and four sets of three, chosen from the tiles seen in the recorded playthrough."""
import itertools
import numpy as np

# the picture chip's colours as Mesen shows them
NES = np.array([int(x, 16) for x in """666666 002A88 1412A7 3B00A4 5C007E 6E0040 6C0600 561D00 333500 0B4800 005200 004F08 00404D 000000 000000 000000
ADADAD 155FD9 4240FF 7527FE A01ACC B71E7B B53120 994E00 6B6D00 388700 0C9300 008F32 007C8D 000000 000000 000000
FFFEFF 64B0FF 9290FF C676FF F36AFF FE6ECC FE8170 EA9E22 BCBE00 88D800 5CE430 45E082 48CDDE 4F4F4F 000000 000000
FFFEFF C0DFFF D3D2FF E8C8FF FBC2FF FEC4EA FECCC5 F7D8A5 E4E594 CFEF96 BDF4AB B3F3CC B5EBF2 B8B8B8 000000 000000""".split()])
NES = np.stack([NES >> 16, NES >> 8 & 255, NES & 255], 1).astype(np.uint8)
USE = [n for n in range(64) if n & 15 < 13 and n != 0x30] + [0x0F, 0x2D, 0x3D]
PAIRS = np.array(list(itertools.combinations(range(16), 2)))
MELT = .8                      # how bad it is when two colours of a tile become one


def lab(rgb):
    v = np.asarray(rgb, float) / 255; v = np.where(v <= .04045, v / 12.92, ((v + .055) / 1.055) ** 2.4)
    lms = np.cbrt(v @ np.array([[.4122, .2119, .0883], [.5363, .6807, .2817], [.0514, .1074, .6300]]))
    return lms @ np.array([[.2105, 1.9780, .0259], [.7936, -2.4286, .7828], [-.0041, .4506, -.8087]]) * [1, 1.3, 1.3]


LAB = lab(NES)


def rgb16(raw): return np.array([((raw[2 * i] & 15) * 17, (raw[2 * i + 1] >> 4) * 17, (raw[2 * i + 1] & 15) * 17) for i in range(16)], np.uint8)


def nearest_of(L):
    """For each of 16 colours the NES's one that stands for it: near in lightness and hue, and different ones for colours that differ."""
    return np.sqrt(((L[:, None] - LAB[USE][None]) ** 2).sum(2)).argmin(1)


def badness(L):
    """16 x len(USE): how bad each of the NES's colours is for each of the game's. Far off is worse than twice half as far, and what is not the
    colour that stands for it elsewhere shows at the edges of the tiles."""
    d = np.sqrt(((L[:, None] - LAB[USE][None]) ** 2).sum(2)); own = LAB[USE][nearest_of(L)]
    apart = np.sqrt(((own[:, None] - LAB[USE][None]) ** 2).sum(2)); return d + 2.5 * d * d + .35 * apart


def solve(rgb, tiles, tries=5, seed=1, black=True):
    """rgb: 16 colours; tiles: {pixels of each colour in a tile, bytes: times}. Gives (error, 13 colours as places in USE)."""
    L = lab(rgb); D = badness(L); between = np.sqrt(((L[:, None] - L[None]) ** 2).sum(2))[PAIRS[:, 0], PAIRS[:, 1]]
    top = sorted(tiles.items(), key=lambda t: (-t[1], t[0]))[:2500]
    H = np.array([np.frombuffer(k, np.uint8) for k, _ in top], float) ** .7; w = np.array([n for _, n in top], float) ** .4; W = np.minimum(H[:, PAIRS[:, 0]], H[:, PAIRS[:, 1]]) * MELT
    n = len(USE); used = (H * w[:, None]).sum(0)
    def costs(rest):
        base = D[:, rest].min(1); at = D[:, rest].argmin(1); M = np.minimum(base[:, None], D); new = D < base[:, None]; which = np.where(new, 99, at[:, None])
        return H @ M + W @ ((which[PAIRS[:, 0]] == which[PAIRS[:, 1]]) * between[:, None])
    best = None; rng = np.random.default_rng(seed); likely = np.argsort(D, 1)[:, :3]
    for t in range(tries):
        p = used + 1e-3; pick = lambda: int(likely[rng.choice(16, p=p / p.sum()), rng.integers(2)])
        s = [pick() for _ in range(12)] + [USE.index(0x0F)]; last = 1e30
        while True:
            C = np.stack([costs([s[0], *s[1 + 3 * q:3 + 3 * q]])[:, s[3 + 3 * q]] for q in range(4)], 1)
            for q in range(4):
                others = np.delete(C, q, 1).min(1)
                for k in range(3):
                    if q == 3 and k == 2: continue     # black
                    c = costs([s[0]] + [s[1 + 3 * q + j] for j in range(3) if j != k]); total = w @ np.minimum(c, others[:, None]); b = int(total.argmin()); s[1 + 3 * q + k] = b; C[:, q] = c[:, b]
            c = np.stack([costs(s[1 + 3 * q:4 + 3 * q]) for q in range(4)], 0).min(0); total = w @ c; b = int(total.argmin()); s[0] = b
            if total[b] >= last * .9995: break
            last = total[b]
        if best is None or last < best[0]: best = last, list(s)
    return best[0] / (w @ H.sum(1)), best[1]


def tables(L, s):
    """What stands for each colour in each set, and how bad it is, melting counted: (16x4, 16x4)"""
    D = badness(L); lut = np.zeros((16, 4), int); bad = np.zeros((16, 4))
    for q in range(4): four = [s[0], *s[1 + 3 * q:4 + 3 * q]]; lut[:, q] = D[:, four].argmin(1); bad[:, q] = D[:, four].min(1)
    return lut, bad


def error(L, s, lut, H, w):
    """How bad the picture is with these 13 colours, the sets being given; the best set for each tile."""
    D = badness(L); bad = np.stack([D[np.arange(16), [([s[0]] + s[1 + 3 * q:4 + 3 * q])[lut[c, q]] for c in range(16)]] for q in range(4)], 1)
    c = H @ bad; return (w @ c.min(1)) / (w @ H.sum(1)), c.argmin(1), bad


def fitted(L, s, lut, H, w):
    """The best 13 colours for another palette, if what stands for what stays as it is."""
    D = badness(L); _, best, _ = error(L, s, lut, H, w); s = list(s)
    for _ in range(3):
        share = np.stack([(H * w[:, None])[best == q].sum(0) for q in range(4)], 1)
        for i in range(12):
            pairs = [(c, q) for q in ((i - 1) // 3,) for c in range(16) if lut[c, q] == (i - 1) % 3 + 1] if i else [(c, q) for q in range(4) for c in range(16) if lut[c, q] == 0]
            if sum(share[c, q] for c, q in pairs) > 0: s[i] = int(sum(share[c, q] * D[c] for c, q in pairs).argmin())
        _, best, _ = error(L, s, lut, H, w)
    return s


def packed(L, s, lut, bad, used):
    """used: pixels of each colour. 16 bytes: which of a set's four stands for it, two bits a set; 32: how bad that is; 16: what each of a set's four
    is in the light (the game's colour + 8), which is what most of it is where that is seen."""
    D = badness(L); top = np.sort(bad.ravel())[-6]; weights = np.clip(np.round(bad / max(top, 1e-9) * 15), 0, 15).astype(int); light = []
    for q in range(4):
        four = [s[0], *s[1 + 3 * q:4 + 3 * q]]
        for i in range(4):
            from_ = [c for c in range(16) if lut[c, q] == i]; share = {c | 8: sum(used[k | 8] for k in from_ if k | 8 == c | 8) + 1 for c in from_}
            light.append(int(np.argmin([sum(n * D[c, o] for c, n in share.items()) for o in four])) if share else i)
    return bytes(sum(int(lut[c, q]) << 2 * q for q in range(4)) for c in range(16)) + bytes(int(weights[c, q]) << 4 | int(weights[c, q + 1]) for q in (0, 2) for c in range(16)) + bytes(light)


def codes(s): return bytes(USE[x] for x in s)
