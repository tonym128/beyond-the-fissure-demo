#!/usr/bin/env python3
"""watch.py CORE GAME LABELS OUT FRAMES [every=N] [from=N] [wav] [pics] [random=SEED] [flash]: runs the whole game in an emulator without a window, and notes how it goes."""
import ctypes as C, json, re, sys, time
from pathlib import Path
import numpy as np
from PIL import Image
opt = dict((a.split("=") + ["1"])[:2] for a in sys.argv[6:]); every = int(opt.get("every", 60)); first = int(opt.get("from", 0))
core = C.CDLL(str(Path(sys.argv[1]).resolve())); out = Path(sys.argv[4]); out.mkdir(parents=True, exist_ok=True); frames = int(sys.argv[5])
sym = {n: int(a, 16) for a, n in re.findall(r"al (\w+) \.(\w+)", Path(sys.argv[3]).read_text())}; fmt, pic, held = [0], [None], set(); here = str(out.resolve()).encode(); defaults = {}; heard = []
class Var(C.Structure): _fields_ = [("key", C.c_char_p), ("value", C.c_char_p)]
class Info(C.Structure): _fields_ = [("path", C.c_char_p), ("data", C.c_void_p), ("size", C.c_size_t), ("meta", C.c_char_p)]
def env(cmd, d):
    cmd &= 0xFFFF
    if cmd == 10: fmt[0] = C.cast(d, C.POINTER(C.c_int))[0]; return True
    if cmd in (9, 31): C.cast(d, C.POINTER(C.c_char_p))[0] = here; return True
    if cmd == 16:
        v = C.cast(d, C.POINTER(Var)); i = 0
        while v[i].key: defaults[v[i].key] = v[i].value.split(b"; ", 1)[-1].split(b"|")[0]; i += 1
        return True
    if cmd == 15:
        v = C.cast(d, C.POINTER(Var))[0]
        if v.key in defaults: C.cast(d, C.POINTER(Var))[0].value = defaults[v.key]; return True
    return False
raw = [None]
def video(p, w, h, pitch):
    if p: raw[0] = C.string_at(p, pitch * h), w, h, pitch
def picture():
    b, w, h, pitch = raw[0]
    if fmt[0] == 1: return np.frombuffer(b, np.uint8).reshape(h, pitch)[:, :w * 4].reshape(h, w, 4)[:, :, 2::-1].copy()
    p = np.frombuffer(b, np.uint16).reshape(h, -1)[:, :w]; return np.stack([(p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31], 2).astype(np.uint8)
def audio(p, n):
    if "wav" in opt: heard.append(C.string_at(p, n * 4))
    return n
cb = [C.CFUNCTYPE(C.c_bool, C.c_uint, C.c_void_p)(env), C.CFUNCTYPE(None, C.c_void_p, C.c_uint, C.c_uint, C.c_size_t)(video), C.CFUNCTYPE(None, C.c_int16, C.c_int16)(lambda l, r: None), C.CFUNCTYPE(C.c_size_t, C.c_void_p, C.c_size_t)(audio),
      C.CFUNCTYPE(None)(lambda: None), C.CFUNCTYPE(C.c_int16, *[C.c_uint] * 4)(lambda port, dev, i, k: 0 if port else sum(1 << b for b in held) if k == 256 else int(k in held))]
core.retro_set_environment(cb[0]); core.retro_init()
for n, c in zip(("video_refresh", "audio_sample", "audio_sample_batch", "input_poll", "input_state"), cb[1:]): getattr(core, "retro_set_" + n)(c)
data = Path(sys.argv[2]).read_bytes(); info = Info(str(Path(sys.argv[2]).resolve()).encode(), C.cast(C.c_char_p(data), C.c_void_p), len(data), None); core.retro_load_game.restype = C.c_bool; assert core.retro_load_game(C.byref(info))
core.retro_get_memory_data.restype = C.c_void_p; ram = core.retro_get_memory_data(2); at = lambda n, k=1: int.from_bytes(C.string_at(ram + sym[n], k), "little")
last3 = []; flashes = []; kept = []; notes = []; shots = []; parts = {}; t = time.time(); stuck = 0; last = -1; names = ("shown", "ticks", "clock", "misses", "film"); over = None; pictures = []
import random
rnd = random.Random(int(opt.get('random', 0))); until = 0
for n in range(frames):
    if 'random' in opt and n >= until:           # somebody who presses this and that, mostly to the right
        held.clear(); until = n + rnd.choice((6, 15, 30, 60, 90)); held.update(rnd.choice(((7,), (7,), (7, 0), (7, 0), (0,), (6,), (6, 0), (5,), (4,), (7, 4), (8,), (7, 8), ())))
    if 'random' in opt and (at('part_now') == 0 or at('part_next')): until = 0; held.clear(); held.update((3,) if n % 60 < 6 else ())      # the start screen
    core.retro_run(); v = [at(k, 2) for k in names] + [at("part_now"), at("mode"), at("shown_mode"), at("cam"), at("sc_lo") | at("sc_hi") << 8, (at("qt", 2) - at("qh", 2)) & 2047]; notes.append(v)
    parts.setdefault(v[5], n); stuck = stuck + 1 if v[1] == last else 0; last = v[1]
    if "flash" in opt and n >= first:            # up to 9 pictures unlike what was there before and is there again after
        q = picture()[:240:2, :256:2].astype(np.int16); last3 = (last3 + [(n, q, v)])[-11:]; d = lambda a, b: float((np.abs(a - b).max(2) > 24).mean())
        if len(last3) > 2 and d(last3[-2][1], q) > .08:
            for k in range(3, len(last3) + 1):
                p = last3[-k:]; far = min(min(d(x[1], q), d(x[1], p[0][1])) for x in p[1:-1])
                if far > .08 and far > 2.5 * d(p[0][1], q):
                    flashes.append((p[1][0], k - 2, round(far, 2), "one colour" if (np.ptp(p[1][1][20:100], (0, 1)) < 30).all() else "", v[5], v[9])); kept.extend(x[1].astype(np.uint8) for x in (p[0], p[1], p[-1])) if len(kept) < 72 else None; break
    if n >= first and n % every == 0: shots.append((n, picture()))
    if stuck > 400: print("STUCK at", n, v); break
    if at("run_over"): over = n; break
a = np.array(notes); np.save(out / "notes.npy", a); u = lambda c: np.cumsum(np.diff(a[:, c], prepend=a[0, c]) & 0xFFFF)
print(f"{n + 1} frames in {time.time() - t:.0f} s; ticks {u(1)[-1]}, pictures shown {u(0)[-1]}, clock {u(2)[-1]}, not known {u(3)[-1]}; parts at {parts}; the run was over at {over}; most waiting {a[:, 10].max()}")
if "flash" in opt:
    c = a[:, 8].astype(int); d = np.diff(c); back = [int(i) for i in range(2, len(d)) if d[i] and a[i, 7] == 1 and a[i, 9] == a[i - 3, 9] and any(d[i] * d[i - k] < 0 for k in (1, 2))]
    print("camera there and back:", len(back), back[:10])
    print(len(flashes), "flashes:", *flashes[:60], sep="\n  ")
    if kept:
        s = Image.new("RGB", (128 * 12, 120 * -(-len(kept) // 12)))
        for j, p in enumerate(kept): s.paste(Image.fromarray(p), (j % 12 * 128, j // 12 * 120))
        s.save(out / "flash.png")
if "pics" in opt: np.savez_compressed(out / "pics.npz", n=np.array([n for n, _ in shots]), p=np.stack([p for _, p in shots]))
for i in range(0, len(shots), 30):
    s = Image.new("RGB", (128 * 12, 120 * -(-len(shots[i:i + 30]) // 6)))
    for j, (_, p) in enumerate(shots[i:i + 30]): s.paste(Image.fromarray(p[:240, :256]), (j % 12 * 128, j // 12 * 120))
    s.save(out / f"sheet{i // 30}.png")
if "wav" in opt:
    import wave
    with wave.open(str(out / "sound.wav"), "wb") as w: w.setparams((2, 2, 48000, 0, "NONE", "")); w.writeframes(b"".join(heard))
sys.stdout.flush(); import os; os._exit(0)
