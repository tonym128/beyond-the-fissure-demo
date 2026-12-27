#!/usr/bin/env python3
"""Runs in the container: plays /game.iso in xemu and leaves in /out what lr.py leaves: a picture every so many
frames of 1/60 s, sound.npy with the loudness of each frame, info.json.

usage: run.py FRAMES EVERY WAIT [KEYS]    WAIT: seconds of the console's own start to leave out; KEYS as for lr.py
"""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
import numpy as np

frames, every, wait = int(sys.argv[1]), int(sys.argv[2]), float(sys.argv[3])
keys = [(int(k.partition(":")[0]), k.partition(":")[2]) for k in (sys.argv[4] if len(sys.argv) > 4 else "").split(",") if k]
NAMES = {"up": "Up", "down": "Down", "left": "Left", "right": "Right", "start": "Return", "select": "BackSpace"}
OUT, HOME, RATE = Path("/out"), Path("/tmp/home"), 48000
HOME.mkdir()
shutil.copy("/xemu/hdd/xbox_hdd.qcow2", HOME / "hdd.qcow2")
(HOME / "xemu.toml").write_text(f"""[general]
show_welcome = false
[general.updates]
check = false
[input]
background_input_capture = true
[input.bindings]
port1_driver = 'usb-xbox-gamepad'
port1 = 'keyboard'
[display]
filtering = 'nearest'
[display.window]
startup_size = '640x480'
fullscreen_on_startup = true
vsync = false
[display.ui]
show_menubar = false
show_notifications = false
[sys.files]
bootrom_path = '/xemu/bios/mcpx_1.0.bin'
flashrom_path = '/xemu/bios/Complex_4627.bin'
hdd_path = '{HOME}/hdd.qcow2'
eeprom_path = '{HOME}/eeprom.bin'
dvd_path = '/game.iso'
""")
os.environ.update(HOME=str(HOME), XDG_RUNTIME_DIR=str(HOME), DISPLAY=":7", LIBGL_ALWAYS_SOFTWARE="1", LP_NUM_THREADS="2", SDL_AUDIO_DRIVER="dummy") # one thread a core is more than the container may use
quiet = dict(stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
subprocess.Popen(["Xvfb", ":7", "-screen", "0", "640x480x24"], **quiet)
time.sleep(2)
raw = HOME / "sound.wav" # the only way xemu lets out what goes straight to the console's sound chip, as nxdk's programs do
xemu = subprocess.Popen(["/xemu/x/squashfs-root/usr/bin/xemu", "-config_path", str(HOME / "xemu.toml"), "-audio", f"driver=wav,path={raw},out.frequency={RATE}"], env={**os.environ, "LD_LIBRARY_PATH": "/xemu/x/squashfs-root/usr/lib"},
                        stdout=open(OUT / "xemu.txt", "w"), stderr=subprocess.STDOUT)
time.sleep(wait)
film = subprocess.Popen(["ffmpeg", "-nostats", "-f", "x11grab", "-draw_mouse", "0", "-framerate", f"{60 / every}", "-video_size", "640x480", "-i", ":7", "-r", f"{60 / every}", "-frames:v", str(frames // every), # the rate for what comes out too: ffmpeg guesses it otherwise, now and then two or ten times too high
                         "-start_number", "0", str(HOME / "%06d.png")], stderr=open(OUT / "film.txt", "w"))
# the first picture is taken when ffmpeg is ready, up to half a second later: it says when, and everything is counted from there
while not (first := re.search(r"start: ([\d.]+)", (OUT / "film.txt").read_text())):
    if film.poll() is not None: sys.exit("ffmpeg stopped: see film.txt")
    time.sleep(0.005)
begin = time.monotonic() - (time.time() - float(first[1]))
marks, down, seconds = [], None, frames / 60
while (t := time.monotonic() - begin) < seconds:
    if xemu.poll() is not None: sys.exit(f"xemu stopped: {xemu.returncode}")
    marks.append((t * 60, max(0, raw.stat().st_size - 44) // 4))
    while keys and keys[0][0] <= t * 60:
        key = keys.pop(0)[1]
        if down: subprocess.run(["xdotool", "keyup", down])
        down = None if key == "-" else NAMES.get(key, key)
        if down: subprocess.run(["xdotool", "keydown", down])
    time.sleep(min(0.1, max(0.001, keys[0][0] / 60 - t)) if keys else 0.1)
film.wait(30); xemu.kill()
for f in sorted(HOME.glob("[0-9]*.png")): shutil.copy(f, OUT / f"{int(f.stem) * every:06d}.png")
x = np.fromfile(raw, np.int16, offset=44); x = x[:len(x) // 2 * 2].reshape(-1, 2).mean(1)
at = np.interp(np.arange(frames + 1), *np.array(marks).T).astype(int)
np.save(OUT / "sound.npy", np.array([np.sqrt((x[a:max(b, a + 1)] ** 2).mean()) if a < len(x) else 0.0 for a, b in zip(at, at[1:])]))
(OUT / "info.json").write_text(json.dumps({"fps": 60}))
