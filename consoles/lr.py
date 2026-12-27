#!/usr/bin/env python3
"""Runs a libretro core without a window, presses keys, and saves pictures.

lr.py CORE.so GAME --frames N [--keys "60:start,90:-,120:right+a"] [--every N] [--out DIR] [--system DIR] [--opt k=v]
For cores that draw in memory or with OpenGL.
"""
import argparse, ctypes as C, json, os, sys, time
from pathlib import Path
import numpy as np
from PIL import Image

BUTTONS = dict(b=0, y=1, select=2, start=3, up=4, down=5, left=6, right=7, a=8, x=9, l=10, r=11, l2=12, r2=13, l3=14, r3=15)
ap = argparse.ArgumentParser()
ap.add_argument("core"); ap.add_argument("game")
ap.add_argument("--frames", type=int, default=600); ap.add_argument("--every", type=int, default=60)
ap.add_argument("--keys", default=""); ap.add_argument("--out", default="shots")
ap.add_argument("--system", default="."); ap.add_argument("--opt", action="append", default=[])
ap.add_argument("--device", type=lambda x: int(x, 0), default=1)
ap.add_argument("--wav", action="store_true", help="writes the sound to sound.wav")
ap.add_argument("--memory", action="store_true", help="writes the machine's memory to memory.bin at the end")
ap.add_argument("--watch", type=lambda x: int(x, 0), help="writes two bytes of the machine's memory at this address, once a frame, to watch.npy")
ap.add_argument("--init-first", action="store_true", help="for a core that wants to be started before it is told where pictures and sound go")
ap.add_argument("--verbose", action="store_true")
ap.add_argument("--disks", default="", help="FRAME:INDEX,...: another disk of the playlist into the drive; still:N: the next disk, after the last the first, whenever the picture stood still for N frames")
a = ap.parse_args()
opts = dict(o.split("=", 1) for o in a.opt)
out = Path(a.out); out.mkdir(parents=True, exist_ok=True)
sysdir = os.path.abspath(a.system).encode(); savedir = str(out.resolve()).encode()
a.game, a.core, out = os.path.abspath(a.game), os.path.abspath(a.core), out.resolve()
os.chdir(out) # some cores write their settings where they are started
core = C.CDLL(a.core)
fmt, frame, held, audio = [0], [None], set(), [0, 0]
energy = [0.0, 0]; levels = []
keep, defaults = {}, {}
now, seen = [0], [0]

class HWRender(C.Structure): _fields_ = [("type", C.c_int), ("reset", C.c_void_p), ("get_fb", C.c_void_p), ("get_proc", C.c_void_p), ("depth", C.c_bool), ("stencil", C.c_bool),
    ("bottom_left", C.c_bool), ("major", C.c_uint), ("minor", C.c_uint), ("cache", C.c_bool), ("destroy", C.c_void_p), ("debug", C.c_bool)]
class GL:
    """An OpenGL context without a window (EGL, surfaceless), with one frame buffer for the core to draw in."""
    SIZE = 2048
    def __init__(self, hw):
        self.hw, self.egl = hw, C.CDLL("libEGL.so.1")
        e = self.egl
        for f in ("eglGetProcAddress", "eglCreateContext", "eglGetPlatformDisplay"): getattr(e, f).restype = C.c_void_p
        dpy = C.c_void_p(e.eglGetPlatformDisplay(0x31DD, None, None))
        if not e.eglInitialize(dpy, None, None): raise SystemExit("no EGL display")
        gles = hw.type in (2, 4, 5)
        e.eglBindAPI(0x30A0 if gles else 0x30A2)
        cfg, n = C.c_void_p(), C.c_int()
        e.eglChooseConfig(dpy, (C.c_int * 5)(0x3040, 0x40 if gles else 8, 0x3033, 1, 0x3038), C.byref(cfg), 1, C.byref(n))
        if not n.value: e.eglChooseConfig(dpy, (C.c_int * 3)(0x3040, 0x40 if gles else 8, 0x3038), C.byref(cfg), 1, C.byref(n))
        major, minor = (max(hw.major, 3), hw.minor if hw.major >= 3 else 3) if not gles else (max(hw.major, 3), hw.minor)
        attr = [0x3098, major, 0x30FB, minor] + ([] if gles else [0x30FD, 1 if hw.type == 3 else 2]) + [0x3038]
        ctx = C.c_void_p(e.eglCreateContext(dpy, cfg, None, (C.c_int * len(attr))(*attr)))
        if not ctx.value or not e.eglMakeCurrent(dpy, None, None, ctx): raise SystemExit(f"no OpenGL {major}.{minor} context")
        self.fn = lambda name, *t: C.CFUNCTYPE(None, *t)(e.eglGetProcAddress(name.encode()))
        self.PROC = C.CFUNCTYPE(C.c_void_p, C.c_char_p)(lambda s: e.eglGetProcAddress(s))
        self.FB = C.CFUNCTYPE(C.c_size_t)(lambda: self.fbo.value)
        hw.get_fb = C.cast(self.FB, C.c_void_p).value; hw.get_proc = C.cast(self.PROC, C.c_void_p).value
        I, U = C.c_int, C.c_uint; p = C.POINTER(U)
        self.fbo, tex, rb = U(), U(), U()
        self.fn("glGenTextures", I, p)(1, C.byref(tex)); self.fn("glBindTexture", U, U)(0xDE1, tex)
        self.fn("glTexImage2D", U, I, I, I, I, I, U, U, C.c_void_p)(0xDE1, 0, 0x8058, self.SIZE, self.SIZE, 0, 0x1908, 0x1401, None)
        self.fn("glTexParameteri", U, U, I)(0xDE1, 0x2801, 0x2600)
        self.fn("glGenFramebuffers", I, p)(1, C.byref(self.fbo)); self.fn("glBindFramebuffer", U, U)(0x8D40, self.fbo)
        self.fn("glFramebufferTexture2D", U, U, U, U, I)(0x8D40, 0x8CE0, 0xDE1, tex, 0)
        self.fn("glGenRenderbuffers", I, p)(1, C.byref(rb)); self.fn("glBindRenderbuffer", U, U)(0x8D41, rb)
        self.fn("glRenderbufferStorage", U, U, I, I)(0x8D41, 0x88F0, self.SIZE, self.SIZE)
        self.fn("glFramebufferRenderbuffer", U, U, U, U)(0x8D40, 0x821A, 0x8D41, rb)
    def ready(self): C.CFUNCTYPE(None)(self.hw.reset)()
    def read(self, w, h):
        self.fn("glBindFramebuffer", C.c_uint, C.c_uint)(0x8CA8, self.fbo)
        self.fn("glBindBuffer", C.c_uint, C.c_uint)(0x88EB, 0); self.fn("glPixelStorei", C.c_uint, C.c_int)(0xD05, 1); self.fn("glPixelStorei", C.c_uint, C.c_int)(0xD02, 0)
        buf = C.create_string_buffer(w * h * 4)
        self.fn("glReadPixels", *[C.c_int] * 4, C.c_uint, C.c_uint, C.c_void_p)(0, 0, w, h, 0x1908, 0x1401, buf)
        px = np.frombuffer(buf, np.uint8).reshape(h, w, 4)[:, :, :3]
        return px[::-1] if self.hw.bottom_left else px
gl = [None]
class GameInfo(C.Structure): _fields_ = [("path", C.c_char_p), ("data", C.c_void_p), ("size", C.c_size_t), ("meta", C.c_char_p)]
class Var(C.Structure): _fields_ = [("key", C.c_char_p), ("value", C.c_char_p)]
class SysInfo(C.Structure): _fields_ = [("name", C.c_char_p), ("ver", C.c_char_p), ("ext", C.c_char_p), ("fullpath", C.c_bool), ("block", C.c_bool)]
class Disks(C.Structure): _fields_ = [("eject", C.CFUNCTYPE(C.c_bool, C.c_bool)), ("ejected", C.CFUNCTYPE(C.c_bool)), ("which", C.CFUNCTYPE(C.c_uint)), ("choose", C.CFUNCTYPE(C.c_bool, C.c_uint)), ("count", C.CFUNCTYPE(C.c_uint)), ("rest", C.c_void_p * 2)]
disks = [None]
LOG = C.CFUNCTYPE(None, C.c_int, C.c_char_p)
def log(level, text):
    if a.verbose or level >= 3: sys.stderr.write(f"[{level}] {text.decode(errors='replace')}")
log_cb = LOG(log)

ENV = C.CFUNCTYPE(C.c_bool, C.c_uint, C.c_void_p)
def env(cmd, data):
    cmd &= 0xFFFF
    if cmd == 10: fmt[0] = C.cast(data, C.POINTER(C.c_int))[0]; return True
    if cmd in (9, 31): C.cast(data, C.POINTER(C.c_char_p))[0] = sysdir if cmd == 9 else savedir; return True
    if cmd == 15:
        v = C.cast(data, C.POINTER(Var))[0]; k = v.key.decode()
        if k not in opts and k in defaults: opts[k] = defaults[k]
        if k in opts: keep[k] = opts[k].encode(); C.cast(data, C.POINTER(Var))[0].value = keep[k]; return True
        return False
    if cmd == 16: # the core's settings, "words; first|second": the first is the default
        v = C.cast(data, C.POINTER(Var)); i = 0
        while v[i].key: defaults[v[i].key.decode()] = v[i].value.decode(errors="replace").split("; ", 1)[-1].split("|")[0]; i += 1
        return True
    if cmd == 35 and a.verbose: # what can be plugged in
        class D(C.Structure): _fields_ = [("name", C.c_char_p), ("id", C.c_uint)]
        class I(C.Structure): _fields_ = [("types", C.POINTER(D)), ("n", C.c_uint)]
        port = C.cast(data, C.POINTER(I))[0]
        for i in range(port.n): print("device", hex(port.types[i].id), port.types[i].name)
        return True
    if cmd == 17: C.cast(data, C.POINTER(C.c_bool))[0] = False; return True
    if cmd == 27: C.cast(data, C.POINTER(C.c_void_p))[0] = C.cast(log_cb, C.c_void_p).value; return True
    if cmd == 3: C.cast(data, C.POINTER(C.c_bool))[0] = True; return True
    if cmd == 14:
        hw = C.cast(data, C.POINTER(HWRender))[0]
        if hw.type not in (1, 2, 3, 4, 5): return False
        gl[0] = GL(hw); return True
    if cmd == 13: disks[0] = C.cast(data, C.POINTER(Disks))[0]; return True
    if cmd in (32, 37): return True # the size of the picture: it comes with each picture
    if cmd == 56: C.cast(data, C.POINTER(C.c_uint))[0] = 1; return True # prefers OpenGL
    return False
VID = C.CFUNCTYPE(None, C.c_void_p, C.c_uint, C.c_uint, C.c_size_t)
def video(p, w, h, pitch):
    if not p: return
    seen[0] += 1
    if p == C.c_void_p(-1).value:
        if now[0] % a.every == 0 and w and h: frame[0] = gl[0].read(w, h).copy()
        return
    raw = np.frombuffer(C.string_at(p, pitch * h), np.uint8).reshape(h, pitch)
    if fmt[0] == 1 and pitch >= w * 4: px = raw.reshape(h, -1, 4)[:, :w, [2, 1, 0]]
    else:
        v = raw.view(np.uint16)[:, :w].astype(np.uint32)
        r, g, b = ((v >> 11), (v >> 6) & 31, v & 31) if fmt[0] in (1, 2) else ((v >> 10) & 31, (v >> 5) & 31, v & 31)
        px = (np.stack([r, g, b], 2) * 255 // 31).astype(np.uint8)
    frame[0] = px.copy()
AUD = C.CFUNCTYPE(None, C.c_int16, C.c_int16); AUDB = C.CFUNCTYPE(C.c_size_t, C.c_void_p, C.c_size_t)
raw_audio = []
def audb(p, n):
    if n: s = np.frombuffer(C.string_at(p, n * 4), np.int16); raw_audio.append(s) if a.wav else None; s = s.astype(float); audio[0] = max(audio[0], int(np.abs(s).max())); audio[1] += n; energy[0] += float((s * s).sum()); energy[1] += s.size
    return n
def aud1(l, r): audio[0] = max(audio[0], abs(l), abs(r)); audio[1] += 1; energy[0] += l * l + r * r; energy[1] += 2
POLL = C.CFUNCTYPE(None); INP = C.CFUNCTYPE(C.c_int16, C.c_uint, C.c_uint, C.c_uint, C.c_uint)
def inp(port, dev, idx, i):
    if port or dev & 0xFF != 1: return 0
    if i == 256: return sum(1 << b for b in held)
    return int(i in held)
cbs = [ENV(env), VID(video), AUD(aud1), AUDB(audb), POLL(lambda: None), INP(inp)]
for n, c in zip(("environment", "video_refresh", "audio_sample", "audio_sample_batch", "input_poll", "input_state"), cbs):
    getattr(core, "retro_set_" + n)(c)
    if a.init_first and n == "environment": core.retro_init()
if not a.init_first: core.retro_init()
si = SysInfo(); core.retro_get_system_info(C.byref(si)); print(si.name.decode(), si.ver.decode())
data = Path(a.game).read_bytes() if not si.fullpath else b""
info = GameInfo(os.path.abspath(a.game).encode(), C.cast(C.c_char_p(data), C.c_void_p) if data else None, len(data), None)
core.retro_load_game.restype = C.c_bool
if not core.retro_load_game(C.byref(info)): sys.exit("core refused the game")
core.retro_set_controller_port_device(0, a.device)
if gl[0]: gl[0].ready()
class AV(C.Structure): _fields_ = [("w", C.c_uint), ("h", C.c_uint), ("mw", C.c_uint), ("mh", C.c_uint), ("aspect", C.c_float), ("fps", C.c_double), ("rate", C.c_double)]
av = AV(); core.retro_get_system_av_info(C.byref(av))
events = []
still = int(a.disks[6:]) if a.disks.startswith("still:") else 0; moved = 0
changes_of_disk = [] if still else [tuple(map(int, e.split(":"))) for e in filter(None, a.disks.split(","))]
for e in filter(None, a.keys.split(",")):
    t, k = e.split(":"); events.append((int(t), {BUTTONS[x] for x in k.split("+") if x != "-"}))
events.sort(key=lambda e: e[0])
watched = []
if a.watch is not None: core.retro_get_memory_data.restype = C.c_void_p; ram = core.retro_get_memory_data(2)
t0 = time.time(); last = None; changes = 0
for f in range(a.frames):
    if gl[0] and not audio[1]: # some load in the background: no sound, not even silence, until the game runs
        while not (seen[0] and audio[1]) and time.time() - t0 < 20: core.retro_run(); time.sleep(.005)
    while events and events[0][0] <= f: held.clear(); held.update(events.pop(0)[1])
    now[0] = f
    for at, n in changes_of_disk:
        if f == at: disks[0].eject(True)
        if f == at + 50: print("disk", disks[0].choose(n), n, "of", disks[0].count())
        if f == at + 60: disks[0].eject(False)
    core.retro_run()
    if a.watch is not None: watched.append(int.from_bytes(C.string_at(ram + a.watch, 2), "little"))
    levels.append((energy[0] / energy[1]) ** 0.5 if energy[1] else 0.0); energy[:] = [0.0, 0]
    if f % a.every == 0 and frame[0] is not None:
        Image.fromarray(frame[0]).save(out / f"{f:06d}.png")
        if last is None or last.shape != frame[0].shape or (last != frame[0]).any(): changes += 1; moved = f
        if still and f - moved > still: changes_of_disk.append((f + 1, (disks[0].which() + 1) % disks[0].count())); moved = f + 60
        last = frame[0]
print(f"{a.frames} frames in {time.time()-t0:.1f}s; {changes} different pictures; loudest {audio[0]}, {audio[1]} samples")
if a.wav:
    import wave
    with wave.open(str(out / 'sound.wav'), 'wb') as w: w.setparams((2, 2, round(av.rate), 0, 'NONE', '')); w.writeframes(np.concatenate(raw_audio).tobytes())
if a.memory:
    core.retro_get_memory_data.restype = C.c_void_p; core.retro_get_memory_size.restype = C.c_size_t
    n = core.retro_get_memory_size(2); print("memory", n); (out / "memory.bin").write_bytes(C.string_at(core.retro_get_memory_data(2), n) if n else b"")
if watched: np.save(out / 'watch.npy', np.array(watched))
np.save(out / 'sound.npy', np.array(levels)); (out / 'info.json').write_text(json.dumps(dict(fps=av.fps, core=si.name.decode(), version=si.ver.decode())))
sys.stdout.flush(); os._exit(0)
