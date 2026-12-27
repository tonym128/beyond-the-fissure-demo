#!/usr/bin/env python3
"""play.py CORE GAME LABELS OUT [careless]: plays the level by looking at the game's own memory, and says how it went. careless: stands up in front of
the ceratops, to see that it charges."""
import ctypes as C, re, sys
from pathlib import Path
import numpy as np
from PIL import Image
core = C.CDLL(str(Path(sys.argv[1]).resolve())); out = Path(sys.argv[4]); out.mkdir(parents=True, exist_ok=True); careless = "careless" in sys.argv
sym = {n: int(a, 16) for a, n in re.findall(r"al (\w+) \.(\w+)", Path(sys.argv[3]).read_text())}; fmt, pic, held, loud = [0], [None], set(), [0]; here = str(out.resolve()).encode(); defaults = {}; keep = {}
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
def video(p, w, h, pitch):
    if p: pic[0] = np.frombuffer(C.string_at(p, pitch * h), np.uint8).reshape(h, pitch)[:, :w * 4].reshape(h, w, 4)[:, :, 2::-1].copy() if fmt[0] == 1 else np.frombuffer(C.string_at(p, pitch * h), np.uint16).reshape(h, -1)[:, :w].copy()
heard = []
def audio(p, n):
    if n: heard.append(C.string_at(p, n * 4))
    loud[0] = max(loud[0], int(np.abs(np.frombuffer(C.string_at(p, n * 4), np.int16).astype(int)).max())) if n else loud[0]; return n
cb = [C.CFUNCTYPE(C.c_bool, C.c_uint, C.c_void_p)(env), C.CFUNCTYPE(None, C.c_void_p, C.c_uint, C.c_uint, C.c_size_t)(video), C.CFUNCTYPE(None, C.c_int16, C.c_int16)(lambda l, r: None), C.CFUNCTYPE(C.c_size_t, C.c_void_p, C.c_size_t)(audio),
      C.CFUNCTYPE(None)(lambda: None), C.CFUNCTYPE(C.c_int16, *[C.c_uint] * 4)(lambda port, dev, i, k: 0 if port else sum(1 << b for b in held) if k == 256 else int(k in held))]
core.retro_set_environment(cb[0]); core.retro_init()
for n, c in zip(("video_refresh", "audio_sample", "audio_sample_batch", "input_poll", "input_state"), cb[1:]): getattr(core, "retro_set_" + n)(c)
data = Path(sys.argv[2]).read_bytes(); info = Info(str(Path(sys.argv[2]).resolve()).encode(), C.cast(C.c_char_p(data), C.c_void_p), len(data), None); core.retro_load_game.restype = C.c_bool; assert core.retro_load_game(C.byref(info))
core.retro_get_memory_data.restype = C.c_void_p; ram = core.retro_get_memory_data(2); at = lambda n, k=1, o=0: int.from_bytes(C.string_at(ram + sym[n] + o, k), "little")
B, START, UP, DOWN, LEFT, RIGHT, A = 0, 3, 4, 5, 6, 7, 8; gaps, clearing = [(262, 306), (418, 474)], 512; grass = [(546, 598), (620, 672)]
started = finished = None; deaths = 0; states = []; last = 0; shots = []; n = 0; art = [v for v in np.load(Path(sys.argv[3]).with_name("shown.npz")).values()]; checked, wrong, worst = 0, 0, (0, 0)
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "nes2")); import colours
def rgb(p): return np.stack([(p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31], 2) if p.ndim == 2 else p.astype(int)
def scrolled(p, cam):
    """Dots that are not as they were drawn, away from the hero."""
    want = np.concatenate([a[:, (cam >> k) + 8:(cam >> k) + 256] for a, k in zip(art, (2, 1, 0))]); bad = np.abs(rgb(p)[24:224, 8:] - colours.NES[want].astype(int)).max(2) > 12
    me = at("hx", 2, 1) - cam - 8; bad[:, max(0, me - 40):me + 40] = False; return int(bad.sum())
for n in range(6000):
    held.clear(); x, state, beast, mode = at("hx", 2, 1), at("state"), at("bstate"), at("mode")
    if mode == 0:
        if started: finished = n; break
        if n > 60 and n % 40 < 5: held.add(START)
    elif state == 2: deaths += last != 2
    else:
        started = started or n; clear = x < clearing - 20
        if clear or careless: held.add(RIGHT) if clear or beast < 6 and x < 610 else None
        else:       # hide while it looks, or is about to; go on while it grazes
            inside = next((g for g in grass if g[0] <= x <= g[1]), None); far = inside is None or x < inside[1] - 6; ready_ = at("btime")
            if beast in (0, 1): held.add(RIGHT if x < 590 else DOWN)
            elif beast == 2: held.add(DOWN if inside and x > inside[1] - 12 and ready_ > 6 else RIGHT)
            elif inside: held.add(DOWN)
            else: held.add(RIGHT)
        if any(g[0] - 14 <= x <= g[0] + 2 for g in gaps): held.add(A)
        if state == 1: held.add(A)
    last = state; cam_was = at("cam", 2); core.retro_run()
    if mode and beast == 0 and state < 2 and at("dark") == 0 and started and n > started + 60:
        k = min(scrolled(pic[0], c) for c in (cam_was, at("cam", 2))); checked += 1; wrong += k > 0; worst = max(worst, (k, n))
    if not states or states[-1][1] != beast and mode: states.append((n, beast, x))
    if n % 12 == 0 and mode and (x > 470 or n % 48 == 0): shots.append(pic[0])
    if careless and deaths and n % 60 == 0 and last != 2: break
print(f"{'careless: ' if careless else ''}started at {started}, finished at {finished}, {deaths} deaths, late {at('late')} of {n} frames, loudest {loud[0]}; {wrong} of {checked} scrolled pictures not exact, worst {worst}; ceratops " + " ".join(f"{b}@{a}:{x}" for a, b, x in states))
shots = shots[::max(1, len(shots) // 20)][:20]; sheet = Image.new("RGB", (1280, 240 * -(-len(shots) // 5)))
for i, p in enumerate(shots):
    if p.ndim == 2: p = np.stack([(p >> 11) * 8, (p >> 5 & 63) * 4, (p & 31) * 8], 2).astype(np.uint8)
    sheet.paste(Image.fromarray(p), (i % 5 * 256, i // 5 * 240))
sheet.save(out / "play.png")
import wave
with wave.open(str(out / "sound.wav"), "wb") as w: w.setparams((2, 2, 48000, 0, "NONE", "")); w.writeframes(b"".join(heard))
ok = deaths > 0 and any(b == 6 for _, b, _ in states) if careless else finished is not None and deaths == 0; print("ok" if ok else "FAILED"); sys.stdout.flush()
import os; os._exit(not ok)
