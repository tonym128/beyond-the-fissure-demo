#!/usr/bin/env python3
"""Plays the console builds in emulators and writes down how they did, in results/.

usage: check.py NAME[/EMULATOR]... [--only play|input|boot]

boot   the file from dist/consoles/ starts by itself, with moving pictures and sound
play   the recorded run, prologue to ending, on the --replay build: every sampled picture and the
       loudness over time are compared with our own engine's
input  the file from dist/consoles/, with somebody pressing the controller's buttons
"""
import argparse, fcntl, concurrent.futures as cf, datetime, gzip, hashlib, json, os, re, subprocess, sys, threading, zipfile
from pathlib import Path
import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
import build as B
CORES, TEST = B.WORK / "cores", B.WORK / "test"
TICKS = 50
GOOD, AVERAGE = 6.0, 3.0    # % of a picture's 80x50 cells that may be off: in one picture, and on average
REUSE = False               # look again at the pictures of the last run
SOUND = 0.6                 # correlation of loudness over time


def reference():
    """(part, loudness, pictures), one entry for two ticks."""
    exe, out = B.WORK / "reference", B.WORK / "reference.bin"
    srcs = [HERE / "reference.cpp"] + [ROOT / "src" / s for s in ("engine/video.cpp engine/resource.cpp engine/vm.cpp engine/sound.cpp "
            "engine/game_data_rom.cpp hal/display.cpp hal/storage.cpp").split()]
    needs = srcs + sorted((ROOT / "data").iterdir()) + [ROOT / "tests/nes/play.keys"]
    if not out.exists() or out.stat().st_mtime < max(f.stat().st_mtime for f in needs):
        B.replay_header(B.WORK / "replay_keys.h")
        subprocess.run(["g++", "-std=c++11", "-O2", f"-I{ROOT}/include", f"-I{ROOT}/src", f"-I{B.WORK}", *map(str, srcs), "-o", str(exe)], check=True)
        subprocess.run([str(exe), str(out)], check=True, cwd=ROOT, stdout=subprocess.DEVNULL)
    r = np.fromfile(out, np.dtype([("part", "<f4"), ("rms", "<f4"), ("pic", "u1", (50, 80, 3))]))
    return r["part"].astype(int), r["rms"], r["pic"]


def in_colours(kind, pics):
    """The reference's pictures in the colours chosen for an EGA card (tools/ega_palettes.json): "16", or "64" for 16 of 64;
    or "cga", where a colour is what its dots are together (tools/cga_palettes.json); or "text", characters (tools/text_palettes.py). The colour numbers
    are in the trace of the same run that `make test-original` leaves."""
    trace = ROOT / ".dev/engines/trace"
    if not trace.exists(): raise RuntimeError("no .dev/engines/trace: run make test-original")
    sys.path.insert(0, str(ROOT / "tools")); import cga_palettes as D, ega_palettes as E, text_palettes as T
    def colours(s):
        if kind == "cga": return E.EGA[[s[1], *D.SETS[s[0]]]][[[int(c) for c in s[2][k:k + 4]] for k in range(0, 64, 4)]].mean(1)
        return E.EGA64[list(bytes.fromhex(s))] if kind == "64" else E.EGA[[int(c, 16) for c in s]]
    chosen, out, page, tick, made = json.loads({"cga": D, "text": T}.get(kind, E).OUT.read_text()), np.zeros_like(pics), None, 0, {}
    last = seen = None
    with gzip.open(trace) as f:
        while len(head := f.read(3)) == 3:
            if head[2]: page = f.read(32032)
            if page and tick % 2 == 0 and tick // 2 < len(out):
                key = head[0], page[32000:]
                if key not in made:
                    s = (chosen["64"] if kind == "64" else chosen).get(str(key[0]), {}).get(key[1].hex())
                    made[key] = s if s is None or kind == "text" else colours(s)
                if kind == "text" and made[key]: # one place a character
                    if page is not last:
                        ch, fg, bg = T.cells(E.pixels(page), made[key]["fill"], made[key]["solid"] and [int(c, 16) for c in made[key]["solid"]], chosen["edge"])
                        c = (np.array(chosen["cover"])[ch] * np.where((ch >= 0xC0) & (ch < 0xE0), 1, 8 / 9))[..., None]; # a VGA card adds a ninth, empty column
                        seen, last = E.EGA[fg] * c + E.EGA[bg] * (1 - c), page
                    out[tick // 2] = seen
                elif made[key] is not None: out[tick // 2] = made[key][E.pixels(page)].reshape(50, 4, 80, 4, 3).mean((1, 3))
            tick += 1
    if abs(tick // 2 - len(out)) > 5: raise RuntimeError(f"the trace is of another run: {tick} ticks, not {len(out) * 2}")
    return out


def emulate(name, emu, game, tag, frames, every, keys=""):
    e = B.LIST[name]["emulators"][emu]
    out = TEST / f"{name}-{e['core']}{e.get('tag', '')}-{tag}"
    out.mkdir(parents=True, exist_ok=True)
    for f in out.iterdir():
        if f.suffix in (".png", ".npy"): f.unlink() # pictures of an earlier run
    for f, size in e.get("blank", {}).items(): # a file the program wants to see, whose contents this emulator does not use
        (out / f).parent.mkdir(parents=True, exist_ok=True); (out / f).write_bytes(bytes(size))
    if e["core"] == "pico8":
        pico8(game, out, 1500)
        return out, np.load(out / "sound.npy"), json.loads((out / "info.json").read_text())
    if e["core"] == "xemu":
        xemu(game, out, frames, every, e["wait"], keys)
        return out, np.load(out / "sound.npy"), json.loads((out / "info.json").read_text())
    if e["core"] == "web": # the version for a browser, in one
        with zipfile.ZipFile(game.with_name(game.stem + "-web.zip")) as z:
            for i in z.infolist(): (out / Path(i.filename).name).write_bytes(z.read(i))
        subprocess.run(["node", str(HERE / "pico8/web.mjs"), str(out), str(out), str(frames), str(every), str(frames - 160 if keys else 0), keys], check=True, timeout=300)
        info = json.loads((out / "info.json").read_text())
        return out, np.array([info["loudest"] * 32767]), info
    cmd = [sys.executable, str(HERE / "lr.py"), str(CORES / f"{e['core']}_libretro.so"), str(game), "--frames", str(frames), "--every", str(every), "--out", str(out),
           "--keys", keys, "--device", str(e.get("device", 1)), "--system", str(B.WORK / "system"), *sum((["--opt", f"{k}={v}"] for k, v in e.get("options", {}).items()), []), *e.get("arguments", [])]
    with open(out / "log.txt", "w") as log:
        code = subprocess.run(cmd, stdout=log, stderr=log, timeout=1500).returncode
    if code or not (out / "sound.npy").exists(): raise RuntimeError(f"the emulator stopped: see {out.relative_to(ROOT)}/log.txt")
    return out, np.load(out / "sound.npy"), json.loads((out / "info.json").read_text())


def xemu(game, out, frames, every, wait, keys):
    """xemu in a container of its own. It has to find itself, the console's BIOS and an empty disk in .dev/consoles/xemu."""
    subprocess.run(["docker", "build", "-q", "-t", "btf-xemu", str(HERE / "xemu")], check=True, capture_output=True)
    (out / "sound.npy").unlink(missing_ok=True)
    with open(out / "log.txt", "w") as log:
        code = subprocess.run(["docker", "run", "--rm", "--network", "none", "--cpus", "4", "-v", f"{B.WORK / 'xemu'}:/xemu:ro", "-v", f"{HERE / 'xemu'}:/tool:ro", "-v", f"{game}:/game.iso:ro",
                               "-v", f"{out}:/out", "btf-xemu", "sh", "-c", f"python3 /tool/run.py {frames} {every} {wait} '{keys}'; c=$?; chown {os.getuid()}:{os.getgid()} /out/*; exit $c"],
                              stdout=log, stderr=log, timeout=1500).returncode
    if code or not (out / "sound.npy").exists(): raise RuntimeError(f"the emulator stopped: see {out.relative_to(ROOT)}/log.txt")


def pico8(game, out, seconds):
    """PICO-8 itself plays the recorded run, without a window, its sound going to a file. The cartridge sends its pictures."""
    raw, home = out / "sound.raw", out / "home"
    home.mkdir(exist_ok=True); raw.unlink(missing_ok=True)
    pal = np.frombuffer((game.parent / "palettes.bin").read_bytes(), ">u2").reshape(8, -1, 16)
    env = {**os.environ, "SDL_VIDEODRIVER": "dummy", "SDL_AUDIODRIVER": "disk", "SDL_DISKAUDIOFILE": str(raw)}
    p = subprocess.Popen([str(B.PICO8), "-home", str(home), "-root_path", str(game.parent), "-run", game.name], cwd=game.parent, env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    stop = threading.Timer(seconds, p.kill); stop.start()
    marks, late, last = [], [], len(reference()[0]) * 2 - 20
    try:
        for line in p.stdout:
            m = re.search(rb"@(\d+) (\d+) ([-\d.]+) ([-\d.]+) ([-\d.]+) (\d+)\r?\n$", line)
            if not m: continue
            tick, part = int(m[1]), int(m[2]); px = np.frombuffer(p.stdout.read(5120), np.uint8)
            c = pal[7 if part == 16009 else part - 16001, int(m[6])].astype(int); rgb = np.stack([(c >> s & 15) * 17 for s in (8, 4, 0)], 1).astype(np.uint8)
            frame = int(float(m[4]) * 60); late.append(float(m[3])); marks.append((frame, raw.stat().st_size))
            Image.fromarray(rgb[np.stack([px & 15, px >> 4], 1).reshape(80, 128)]).save(out / f"{frame:06d}.png")
            if tick > last: break
    finally: stop.cancel(); p.kill()
    x = np.fromfile(raw, np.int16).astype(float); raw.unlink()
    f, at = np.array(marks).T; edges = np.interp(np.arange(f[-1] + 2), f, at / 2).astype(int)
    np.save(out / "sound.npy", np.array([np.sqrt((x[a:max(b, a + 1)] ** 2).mean()) if a < len(x) else 0.0 for a, b in zip(edges, edges[1:])]))
    (out / "info.json").write_text(json.dumps({"fps": 60, "latest": max(late)}))


def crop(im, box):
    """The game's 320x200 in the emulator's picture: box is in shares of its width and height."""
    w, h = im.size
    return im.crop((round(box[0] * w), round(box[1] * h), round((box[0] + box[2]) * w), round((box[1] + box[3]) * h)))


def tiny(a):
    return a.reshape(-1, 10, 5, 16, 5, 3).mean((2, 4), dtype=np.float32).reshape(len(a), -1)


def align(mine, pics, step, aside=1.0):
    """Which entry of the reference each picture shows: the cheapest path that only goes forward, at most `step`
    entries a picture, from the start of the run to its end. What comes before and after the run is left out, at a cost of `aside` a
    picture: more than a good match costs, or it would leave out the game itself."""
    from scipy.ndimage import minimum_filter1d
    ref = np.concatenate([tiny(pics[i:i + 1000]) for i in range(0, len(pics), 1000)])
    me = tiny(mine)
    cost = np.sqrt(np.maximum((me ** 2).sum(1)[:, None] + (ref ** 2).sum(1)[None] - 2 * me @ ref.T, 0) / ref.shape[1])
    cost = np.minimum(cost, 60)
    n, m = cost.shape
    D = np.full((n, m), 1e9, np.float32)
    for i in range(n):
        entering = np.full(m, 1e9, np.float32); entering[:step] = i * aside # pictures before the game starts
        if i: entering = np.minimum(entering, minimum_filter1d(D[i - 1], step + 1, origin=step // 2, mode="constant", cval=1e9))
        D[i] = cost[i] + entering
    end = D[:, m - step:].min(1)
    i = int(np.argmin(end + aside * (n - np.arange(n)))) if end.min() < 1e8 else n - 1 # pictures after the run cost the same
    j = int(D[i].argmin()) if end.min() >= 1e8 else m - step + int(D[i, m - step:].argmin())
    path = []
    while True:
        path.append((i, j))
        if i == 0: break
        lo = max(0, j - step)
        k = lo + int(D[i - 1, lo:j + 1].argmin())
        if j < step and i * aside <= D[i - 1, k]: break
        i, j = i - 1, k
    return path[::-1]


def play(name, emu):
    c = B.LIST[name]; e = c["emulators"][emu]
    game = B.WORK / "build" / f"{name}-replay" / c["replay"]
    if not game.exists(): raise RuntimeError("no --replay build")
    parts, loud, pics = reference()
    if e.get("colours"): pics = in_colours(e["colours"], pics)
    every = 30
    good = e.get("good", GOOD)
    if REUSE: out = TEST / f"{name}-{e['core']}{e.get('tag', '')}-play"; sound, info = np.load(out / "sound.npy"), json.loads((out / "info.json").read_text())
    else: out, sound, info = emulate(name, emu, game, "play", int(len(parts) * 2 / TICKS * 60 * e.get("slack", 1.15)) + 900, every)
    fps = info["fps"]
    files = sorted(out.glob("[0-9]*.png"))
    number = {f: int(f.stem) for f in files}
    if e.get("signs"): # it loads for long: LOADING and INSERT DISK, grey on black, are no part of the run, nor is their time
        signs = 0
        for f in files:
            number[f] -= signs * every
            colours = Image.open(f).convert("RGB").getcolors(8)
            if colours and {c for _, c in colours} == {(0, 0, 0), (136, 136, 136)}: signs += 1; del number[f]
        files = list(number)
    mine = np.stack([np.asarray(crop(Image.open(f).convert("RGB"), e["box"]).resize((80, 50), Image.BOX)) for f in files])
    path = align(mine, pics, max(8, int(every / fps * TICKS / 2 * 2.5)), e.get("aside", 1.0))
    seen, offs, when, real, with_him, without = [], [], [], [], {}, {}
    c = e.get("cells", 1) # a console with pixels as large as the cells: compared over 2 x 2 of them, or a thin line weighs too much
    wide = lambda a: a if c == 1 else a.reshape(50 // c, c, 80 // c, c, 3).mean((1, 3)).astype(np.uint8)
    for n, at in path:
        near = range(max(0, at - 6), min(len(pics), at + 7)) # the thumbnails are coarse: the best is close by
        off = [(np.abs(wide(pics[i]).astype(np.int16) - wide(mine[n])).max(2) > 40).mean() * 100 for i in near]
        offs.append(min(off)); when.append((number[files[n]], at)); real.append(int(files[n].stem))
        if min(suit(pics[near.start:near.stop])) >= 4: # he is there all this time: if ours has no crimson at all, he is missing
            k = int(parts[at]); with_him[k] = with_him.get(k, 0) + 1; without[k] = without.get(k, 0) + int(suit(mine[n]) == 0)
        if offs[-1] <= good: seen.append(int(parts[at]))
    if not seen: raise RuntimeError("nothing on the screen looks like the game")
    worst = real[int(np.argmax(offs))]
    order = [p for i, p in enumerate(seen) if i == 0 or p != seen[i - 1]]
    # loudness second by second, at the moments the pictures say it is
    x, y = [], []
    for (n0, t0), (n1, t1) in zip([(a, w[1]) for a, w in zip(real, when)][::2], [(a, w[1]) for a, w in zip(real, when)][2::2]):
        if n1 - n0 <= 3 * every and t1 > t0: x.append(np.sqrt((sound[n0:n1] ** 2).mean())); y.append(np.sqrt((loud[t0:t1] ** 2).mean()))
    match = float(np.corrcoef(np.sqrt(x), np.sqrt(y))[0, 1]) if len(x) > 9 and np.std(x) > 0 else 0.0
    (n0, t0), (n1, t1) = when[0], when[-1]
    r = dict(parts=order, finished=order[:9] == [1, 2, 3, 4, 5, 6, 7, 8, 1], pictures=len(offs), off=round(float(np.mean(offs)), 2), worst=round(max(offs), 2), worst_frame=worst,
             lost=int(sum(o > good for o in offs)), sound=round(match, 2), loudest=int(sound.max()), speed=round((t1 - t0) * 2 / TICKS / ((n1 - n0) / fps) * 100))
    r["hero_missing"] = {k: round(without[k] / v * 100) for k, v in sorted(with_him.items()) if v >= 5}
    r["video_ok"] = bool(r["off"] <= e.get("average", AVERAGE) and r["lost"] <= len(offs) * 0.03 and max(r["hero_missing"].values(), default=0) <= 5)
    r["finished"] = r["finished"] and r["video_ok"] # a black screen is close enough to some dark picture of every part
    r["sound_ok"] = bool(match >= SOUND)
    return r


def suit(p):
    """How much of an 80x50 picture is the crimson of his suit."""
    p = p.astype(np.int16); r, g, b = p[..., 0], p[..., 1], p[..., 2]
    return ((r > 95) & (r > 2.2 * g + 20) & (r > 1.7 * b + 20)).sum((-1, -2))


def hero(im):
    """Where his crimson suit is: left, right, top, bottom, in shares of the picture; None if it is not there."""
    a = np.asarray(im.convert("RGB")).astype(int)
    m = (a[..., 0] > 190) & (a[..., 1] < 60) & (a[..., 2] > 40) & (a[..., 2] < 95)
    if m.sum() < 20 * a.shape[0] * a.shape[1] / 64000: return None
    ys, xs = np.nonzero(m)
    return xs.mean() / a.shape[1], ys.min() / a.shape[0], ys.max() / a.shape[0]


def inputs(name, emu):
    c = B.LIST[name]; e = c["emulators"][emu]
    game = B.DIST / json.loads((HERE / "results" / f"{name}.json").read_text())["file"]
    start, control = e.get("start", 300), e.get("start", 300) + e.get("arrive", 1500)
    act = c["buttons"]
    skip = ",".join(f"{start + i * 30}:{act['action']},{start + i * 30 + 12}:-" for i in range(6))
    def one(what, hold):
        keys = skip + (f",{control}:{act[what]},{control + hold}:-" if what else "")
        out, *_ = emulate(name, emu, game, "input-" + (what or "none"), control + 100, 5, keys)
        return {int(f.stem) - control: hero(crop(Image.open(f), e["box"])) for f in sorted(out.glob("[0-9]*.png")) if int(f.stem) >= control - 60}
    if e.get("colours") in ("cga", "text") or e.get("by_change"): return inputs_by_change(name, emu, game, skip, control, act)
    with cf.ThreadPoolExecutor(e.get("at_once", 5)) as pool:
        idle, right, left, up, down = pool.map(lambda a: one(*a), [(None, 0), ("right", 60), ("left", 40), ("up", 20), ("down", 60)])
    at = lambda run, f, i: run[f - f % 5][i] if run.get(f - f % 5) else float("nan")
    base = [at(idle, 60, i) for i in range(3)]
    r = {"skips the prologue": base[0] == base[0] and len({round(v[0], 2) for k, v in idle.items() if v}) <= 2,
         "right": at(right, 60, 0) > base[0] + 0.02, "left": at(left, 40, 0) < base[0] - 0.01,
         "jump": min((v[2] for k, v in up.items() if v and 0 < k < 90), default=9) < base[2] - 0.02,
         "duck": at(down, 50, 1) > base[1] + 0.02}
    return {k: bool(v) for k, v in r.items()}


def inputs_by_change(name, emu, game, skip, control, act):
    """Where the colours do not tell who the hero is: what is different from the run without a key. Where all four differ is where he stood."""
    e = B.LIST[name]["emulators"][emu]
    def one(a):
        keys = skip + (f",{control}:{act[a[0]]},{control + a[1]}:-" if a[0] else "")
        out, *_ = emulate(name, emu, game, "input-" + (a[0] or "none"), control + 100, 5, keys)
        return {k: np.asarray(crop(Image.open(out / f"{control + k:06d}.png"), e["box"]).convert("RGB").resize((320, 200), Image.NEAREST), int) for k in range(-60, 95, 5)}
    with cf.ThreadPoolExecutor(e.get("at_once", 5)) as pool: idle, *runs = pool.map(one, [(None, 0), ("right", 60), ("left", 40), ("up", 20), ("down", 60)])
    def box(m):                       # left, top, right, bottom of what is more than a few dots
        y, x = np.where(m); return tuple(np.percentile(v, q) for v, q in ((x, 2), (y, 2), (x, 98), (y, 98))) if len(x) > 20 else None
    changed = lambda run, k: (np.abs(run[k] - idle[k]).sum(2) > 60)
    quiet = max(changed(r, k).sum() for r in runs for k in (-60, -30, -5))
    at = {"right": 60, "left": 40, "up": 30, "down": 50}
    d = {n: changed(r, at[n]) for n, r in zip(at, runs)}; b = {n: box(m) for n, m in d.items()}; stood = box(sum(m.astype(int) for m in d.values()) >= 3)
    if not stood or not all(b.values()): return dict.fromkeys(("skips the prologue", "right", "left", "jump", "duck"), False)
    high = stood[3] - stood[1]
    return {k: bool(v) for k, v in {"skips the prologue": quiet < 20 and 15 < high < 60, "right": b["right"][2] > stood[2] + 6, "left": b["left"][0] < stood[0] - 3,
            "jump": b["up"][1] < stood[1] - 4, "duck": b["down"][1] > stood[1] - 4 and b["down"][3] < stood[3] + 6}.items()}


def boot(name, emu):
    game = B.DIST / json.loads((HERE / "results" / f"{name}.json").read_text())["file"]
    out, sound, info = emulate(name, emu, game if game.suffix != ".bin" else game.with_suffix(".cue"), "boot", 2400, 60)
    kinds = len({hashlib.md5(f.read_bytes()).digest() for f in out.glob("[0-9]*.png")})
    return dict(ok=bool(kinds >= 10 and sound.max() > 500), pictures=kinds, loudest=int(sound.max()))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="+"); ap.add_argument("--only", choices=("play", "input", "boot"))
    ap.add_argument("--reuse", action="store_true", help="for play: do not run the emulator, look again at its pictures")
    a = ap.parse_args()
    global REUSE
    REUSE = a.reuse
    jobs = []
    for n in a.names:
        name, _, emu = n.partition("/")
        for k in B.LIST[name].get("emulators", {}):
            can = B.LIST[name]["emulators"][k].get("checks", ("boot", "play", "input"))
            if not emu or k == emu: jobs += [(name, k, w) for w in can if a.only in (None, w)]
    if any(j[2] == "play" for j in jobs): reference()
    def do(j):
        try: return j, {"play": play, "input": inputs, "boot": boot}[j[2]](j[0], j[1])
        except Exception as x: return j, {"error": str(x)}
    with cf.ThreadPoolExecutor(3) as pool:
        for (name, emu, what), r in pool.map(do, jobs):
            print(f"{name:9} {emu:16} {what:6} {json.dumps(r)}", flush=True)
            f = HERE / "results" / f"{name}.json"
            with open(B.WORK / "results.lock", "w") as lock: # several of these may run at once
                fcntl.flock(lock, fcntl.LOCK_EX)
                all_ = json.loads(f.read_text())
                all_.setdefault("checks", {}).setdefault(emu, {})[what] = dict(r, date=datetime.date.today().isoformat())
                f.write_text(json.dumps(all_, indent=1) + "\n")


if __name__ == "__main__": main()
