"""Every shape of the game as lines of one colour, for a picture of 160x96: baked(ORIGINAL, WORK, KEYS) gives them all, and how often each is drawn."""
import importlib.util, pickle, sys, hashlib
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent), str(HERE)]
import bake, shapes
W, H, TOP = 160, 96, 2                 # of the 100 lines, two half pixels are left out above and below
baker = bake.Baker(W, 100)
baker.kx = baker.ky = [v >> 1 for v in range(-1024, 2048)]
FAR = 960


def drawn(job):
    data, shape, place, moves, sizes = job; out = {}
    for z, (x, y) in sizes.items():
        x &= ~1; y &= ~1
        try: l = baker.bake(data, shape, *((x, y) if moves else place), z)
        except IndexError: continue
        if moves:
            if l and max(l) - min(l) > 254: l = {k: r for k, r in l.items() if -77 <= k <= 177}
            x >>= 1; y >>= 1; l = {k - y: [(a - x, b - x, c) for a, b, c in r] for k, r in l.items()}
            out[z] = {k: [(max(a, -FAR), min(b, FAR), c) for a, b, c in r if b >= -FAR and a <= FAR] for k, r in l.items()}
        else: out[z] = {y - TOP: r for y, r in baker.clip(l).items() if TOP <= y < TOP + H}
        out[z] = {y: r for y, r in out[z].items() if r}
    return out


def baked(G, out, keys_file):
    """codes, segments; record: {(segment, shape, place, size): {size: lines}}; key_at: {(part, where): key}; often: {(key, size): times}; lies: {(key, size, x & 7): times}"""
    res = G.resources(); codes = [res[p[1]] for p in G.PARTS]; segment = [{False: p[2], True: G.actors(res, p)} for p in G.PARTS]
    mark = hashlib.sha256(b"".join(res[k] for k in sorted(res)) + Path(keys_file).read_bytes() + Path(__file__).read_bytes()).hexdigest(); keep = out / "baked.pickle"
    if keep.exists():
        d = pickle.loads(keep.read_bytes())
        if d[0] == mark: return res, codes, *d[1:]
    draws = [bake.draws(c) for c in codes]
    key_at = {(i, d[0]): (segment[i][d[2]], d[3], d[4], d[5]) for i in range(len(draws)) for d in draws[i]}; sizes = {k: {k[3]: (0, 0)} for k in key_at.values() if k[3] is not None}
    often, lies = {}, {}
    for part, at, x, y, z, stretch, n in shapes.uses_of(out, keys_file, codes) + shapes.wandering(out, keys_file, codes):
        k = key_at[part, at]; w = n * (1 if stretch < shapes.ELSEWHERE else .01); often[k, z] = often.get((k, z), 0) + w; lies[k, z, x >> 1 & 7] = lies.get((k, z, x >> 1 & 7), 0) + w
        if 0 < z < 1100 and (k[3] is None or z == k[3]) and not k[2] and -1000 < x < 1900 and -1000 < y < 1900:
            s = sizes.setdefault(k, {}); far = lambda p: abs(p[0] - 160) + abs(p[1] - 100)
            if s.get(z, (0, 0)) == (0, 0) or far((x, y)) < far(s[z]): s[z] = x, y
        elif 0 < z < 1100 and k[3] is None: sizes.setdefault(k, {}).setdefault(z, k[2] or (0, 0))
    for k in key_at.values():
        if k not in sizes: sizes[k] = {64: (0, 0)}
        if k[3] is None:
            keep_ = []
            for z in sorted(sizes[k], key=lambda z: (-often.get((k, z), 0), z)):
                if all(max(z, o) > min(z, o) * (1.06 if often.get((k, z), 0) >= 1 else 1.15) for o in keep_): keep_.append(z)
            sizes[k] = {z: sizes[k][z] for z in keep_}
    keys = sorted(sizes, key=str)
    with ProcessPoolExecutor(8) as pool: made = list(pool.map(drawn, [(res[k[0]], k[1], k[2], not k[2] or k[3] is None, sizes[k]) for k in keys], chunksize=16))
    record = dict(zip(keys, made)); keep.write_bytes(pickle.dumps((mark, record, key_at, often, lies)))
    return res, codes, record, key_at, often, lies


def original(folder, out):
    """The Mega Drive's reader of the game's files."""
    spec = importlib.util.spec_from_file_location("original", HERE.parent / "megadrive/pack.py"); old = sys.argv; sys.argv = [old[0], str(folder), str(out)]
    G = importlib.util.module_from_spec(spec); spec.loader.exec_module(G); sys.argv = old; return G
