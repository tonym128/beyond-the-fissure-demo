#!/usr/bin/env python3
"""Builds the game for the consoles in consoles.json, each the same way every time.

usage: build.py [--replay] [NAME...]     (all of them without a name)

Toolchains are containers named by digest, engines are fetched at a commit and patched from
patches/, and results land in dist/consoles/. --replay builds the version that plays the
recorded run by itself, for check.py; that one stays in .dev/consoles/.
"""
import argparse, fcntl, concurrent.futures as cf, datetime, hashlib, json, os, shutil, struct, subprocess, sys, zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HERE = ROOT / "consoles"
WORK = ROOT / ".dev/consoles"
DIST = ROOT / "dist/consoles"
LIST = json.loads((HERE / "consoles.json").read_text())
VERSION = (ROOT / "VERSION").read_text().strip()
# Build times go into some formats; they get the date of the commit instead of now.
EPOCH = "1797984000" # the date inside the files, 2026-12-23: not the clock, nor the last commit, so that the same source gives the same bytes


def source():
    """The commit this is built from; with a + if files that go into a build differ from it."""
    def git(*a): return subprocess.run(["git", *a], cwd=ROOT, capture_output=True, text=True).stdout.strip()
    used = ["data", "consoles", "VERSION", "tools/port_to_original.py", "tools/strips.py", "tests/nes/play.keys", ":!consoles/results"]
    return git("rev-parse", "--short", "HEAD") + ("+" if WITH or git("status", "--porcelain", "--", *used) else "")


WITH = [] # --with FILE: files to take from the working tree instead, to try a change before it is committed


def tree(build):
    """Our engine and data as committed, so that work in progress never ends up in a build."""
    out = build / "tree"
    out.mkdir(parents=True)
    tar = subprocess.run(["git", "archive", "HEAD", "src", "include", "data", "tools"], cwd=ROOT, capture_output=True, check=True).stdout
    subprocess.run(["tar", "x", "-C", out], input=tar, check=True)
    for f in WITH: shutil.copy(ROOT / f, out / f)
    return out


def run(cmd, log, **kw):
    log.write(f"$ {cmd if isinstance(cmd, str) else ' '.join(map(str, cmd))}\n"); log.flush()
    subprocess.run(cmd, check=True, stdout=log, stderr=log, **kw)


def docker(image, script, log, work="/src", env=()):
    run(["docker", "run", "--rm", "-u", f"{os.getuid()}:{os.getgid()}", "-e", "HOME=/tmp", "-e", f"SOURCE_DATE_EPOCH={EPOCH}",
         *sum((["-e", e] for e in env), []), "-v", f"{ROOT}:/src", "-w", work, image, "sh", "-ec", script], log)


def fetch(c, log):
    """The engine at its commit, unpatched, in .dev/consoles/src/."""
    src = WORK / "src" / f"{c['name']}-{c['commit'][:12]}"
    if not (src / ".git").exists():
        src.mkdir(parents=True, exist_ok=True)
        run(["git", "init", "-q", src], log)
        run(["git", "-C", src, "fetch", "-q", "--depth", "1", c["engine"], c["commit"]], log)
        run(["git", "-C", src, "checkout", "-q", "FETCH_HEAD"], log)
    return src


def fresh(c, replay, log):
    """A patched copy to build in."""
    build = WORK / "build" / (c["name"] + ("-replay" if replay else ""))
    shutil.rmtree(build, ignore_errors=True)
    shutil.copytree(fetch(c, log), build, ignore=shutil.ignore_patterns(".git"))
    for f in c.get("drop", ()): # their pictures, menus and sounds, and what the build does not need
        p = build / f
        shutil.rmtree(p) if p.is_dir() else p.unlink()
    patch = HERE / "patches" / f"{c['name']}.patch"
    if patch.exists():
        run(["patch", "-p1", "--no-backup-if-mismatch", "-d", build, "-i", patch], log)
    return build


PICO8 = Path(os.environ.get("PICO8", Path.home() / "Projects/games/pico8/pico-8/pico8"))


def replay_header(path):
    """The recorded run, as {count, keys} a tick; tests/nes/play.keys holds a part and the keys for each."""
    raw = (ROOT / "tests/nes/play.keys").read_bytes()
    runs = []
    for k in raw[1::2]:
        k &= 31
        if runs and runs[-1][1] == k and runs[-1][0] < 65535: runs[-1][0] += 1
        else: runs.append([1, k])
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("// written by consoles/build.py from tests/nes/play.keys\nstatic const struct { unsigned short count; unsigned char keys; } kReplay[] = {\n"
                    + "".join(f"{{{n},{k}}},\n" for n, k in runs) + f"}};\nstatic const unsigned long kReplayRuns = {len(runs)};\n")


def ds_icon(path):
    """A 32x32 bitmap of 16 colours, from the cover drawn for the CHGame."""
    from PIL import Image
    im = Image.open(ROOT / "chgame/cover.png").convert("RGB").resize((32, 32), Image.LANCZOS).quantize(15)
    colours = [(255, 0, 255)] + [tuple(im.getpalette()[i * 3:i * 3 + 3]) for i in range(15)] # the first is see-through
    colours += [(0, 0, 0)] * (16 - len(colours))
    rows = b"".join(bytes((im.getpixel((x, y)) + 1) << 4 | im.getpixel((x + 1, y)) + 1 for x in range(0, 32, 2)) for y in range(31, -1, -1))
    head = struct.pack("<2sIHHIIiiHHIIiiII", b"BM", 118 + len(rows), 0, 0, 118, 40, 32, 32, 1, 4, 0, len(rows), 0, 0, 16, 16)
    path.write_bytes(head + b"".join(bytes((b, g, r, 0)) for r, g, b in colours) + rows)


def original(log):
    with open(WORK / "original.lock", "w") as lock: # several builds may want it at once
        fcntl.flock(lock, fcntl.LOCK_EX)
        run(["make", "original"], log, cwd=ROOT) # only does something if the game has changed
    return ROOT / "dist/original"


def data_into(folder, log, upper=False):
    folder.mkdir(parents=True, exist_ok=True)
    for f in sorted(original(log).iterdir()):
        shutil.copy(f, folder / (f.name.upper() if upper else f.name))


# --- one function a kind of build; each returns the finished file ----------------

def sdl(c, replay, log):
    name = c["name"] + ("-replay" if replay else "")
    build = WORK / "build" / name
    shutil.rmtree(build, ignore_errors=True)
    build.mkdir(parents=True)
    run([sys.executable, "tools/embed_data.py", "data", str(build / "data.cpp")], log, cwd=tree(build))
    replay_header(build / "replay_keys.h")
    major, minor, patch = (int(x) for x in VERSION.split("."))
    here = f"/src/.dev/consoles/build/{name}"
    if "script" in c: # a container without cmake
        docker(c["toolchain"], f"sh /src/consoles/sdl/{c['script']} {here} {'ON' if replay else 'OFF'}", log)
        return build / "out" / c["product"]
    docker(c["toolchain"], f"{c['cmake']} -S /src/consoles/sdl -B {here}/out -DCONSOLE={c['name']} -DDATA_CPP={here}/data.cpp -DGENERATED={here} -DROOT={here}/tree"
           f" -DREPLAY={'ON' if replay else 'OFF'} -DVERSION={VERSION} -DPSP_VERSION={major}.{minor}{patch} -DVITA_VERSION={major:02d}.{minor}{patch}"
           f" && cmake --build {here}/out -j4", log)
    if c["product"].endswith(".vpk"): fixed_zip(build / "out" / c["product"])
    return build / "out" / c["product"]


def native(c, replay, log):
    """Our own engine where we talk to the console ourselves (consoles/native)."""
    name = c["name"] + ("-replay" if replay else "")
    build = WORK / "build" / name
    shutil.rmtree(build, ignore_errors=True)
    build.mkdir(parents=True)
    run([sys.executable, "tools/embed_data.py", "data", str(build / "data.cpp")], log, cwd=tree(build))
    replay_header(build / "replay_keys.h")
    from PIL import Image
    Image.open(ROOT / "chgame/cover.png").convert("RGB").resize((48, 48), Image.LANCZOS).save(build / "icon.png")
    here = f"/src/.dev/consoles/build/{name}"
    docker(c["toolchain"], f"{c['cmake']} -S /src/consoles/native -B {here}/out -DCONSOLE={c['name']} -DDATA_CPP={here}/data.cpp -DGENERATED={here} -DROOT={here}/tree"
           f" -DREPLAY={'ON' if replay else 'OFF'} -DVERSION={VERSION} && cmake --build {here}/out -j4"
           + (f" && sh /src/consoles/native/{c['pack']} {here}/out {VERSION}" if "pack" in c else ""), log)
    return build / "out" / c["product"]


def n64(c, replay, log):
    build = fresh(c, replay, log)
    data_into(build / "assets", log, upper=True)
    replay_header(build / "src/replay_keys.h")
    inst = Path(os.environ.get("N64_INST", Path.home() / "Projects/games/n64/nawt64r/tools/n64inst"))
    env = dict(os.environ, N64_INST=str(inst), PATH=f"{inst}/bin:{os.environ['PATH']}", SOURCE_DATE_EPOCH=EPOCH, BTF_REPLAY="1" if replay else "")
    run(["make", "-C", str(build / "src"), "-j4"], log, env=env)
    return build / "src" / c["product"]


def ds(c, replay, log):
    build = fresh(c, replay, log)
    data_into(build / "nitrofiles/raw", log, upper=True)
    replay_header(build / "arm9/source/replay_keys.h")
    ds_icon(build / "logo.bmp")
    docker(c["toolchain"], "make clean && make -j4 TARGET=btf", log, f"/src/{build.relative_to(ROOT)}", ["BTF_REPLAY=1"] if replay else ())
    return build / c["product"]


def ps1(c, replay, log):
    build = fresh(c, replay, log)
    data_into(build / "data", log)
    replay_header(build / "src/replay_keys.h")
    sdk = WORK / "psxsdk"
    for url, digest in c["sdk"].items():
        z = WORK / "dl" / url.split("/")[-1]
        z.parent.mkdir(exist_ok=True)
        if not z.exists(): run(["curl", "-fsSL", "-o", z, url], log)
        if hashlib.sha256(z.read_bytes()).hexdigest() != digest: raise RuntimeError(f"{z} is not the file expected")
        if not (sdk / f".{z.stem}").exists():
            run(["unzip", "-qo", z, "-d", sdk], log)
            (sdk / f".{z.stem}").touch()
    root = sdk / "PSn00bSDK-0.24-Linux"
    xml = build / "iso.xml"
    day = datetime.datetime.fromtimestamp(int(EPOCH), datetime.timezone.utc).strftime("%Y%m%d%H%M%S00+0")
    xml.write_text(xml.read_text().replace("<identifiers", f'<identifiers creation_date="{day}" modification_date="{day}"', 1)
                   .replace('name="data"', 'name="data" source="${PROJECT_SOURCE_DIR}/data"', 1)) # or the folder gets the time of day
    env = dict(os.environ, PATH=f"{root}/bin:{sdk}/bin:{os.environ['PATH']}", PSN00BSDK_LIBS=str(root / "lib/libpsn00b"), SOURCE_DATE_EPOCH=EPOCH,
               CFLAGS=f"-ffile-prefix-map={build}=.", ASFLAGS=f"-ffile-prefix-map={build}=.") # their error messages name the source files: not where ours are
    run(["cmake", "-S", build, "-B", build / "out", f"-DCMAKE_TOOLCHAIN_FILE={root}/lib/libpsn00b/cmake/sdk.cmake",
         f"-DREPLAY={'ON' if replay else 'OFF'}"], log, env=env)
    run(["cmake", "--build", build / "out", "-j4", "--target", "rawpsx"], log, env=env)
    for f in build.rglob("*"): # the disc holds the files' dates
        if f.parent.name == "data" or f.name == "data" or f.suffix in (".exe", ".cnf"): os.utime(f, (int(EPOCH), int(EPOCH)))
    run(["cmake", "--build", build / "out"], log, env=env)
    return build / "out" / c["product"]


def sega_compilers(log):
    image = "btf-sega"
    if subprocess.run(["docker", "image", "inspect", image], capture_output=True).returncode: # compilers made from the GNU sources: ten minutes or so, once
        run(["docker", "build", "-t", image, HERE / "toolchains/sega"], log)
    return image


def megadrive(c, replay, log):
    """Our own engine for it, on SGDK."""
    sdk = fetch(c, log)
    build = WORK / "build" / (c["name"] + ("-replay" if replay else ""))
    shutil.rmtree(build, ignore_errors=True)
    build.mkdir(parents=True); replay_header(build / "replay_keys.h")
    run([sys.executable, HERE / "megadrive/pack.py", original(log), build, build / "replay_keys.h"], log)
    docker(sega_compilers(log), f"sh consoles/megadrive/build.sh /src/{sdk.relative_to(ROOT)} /src/{build.relative_to(ROOT)}", log, env=["BTF_REPLAY=1"] if replay else ())
    return build / c["product"]


def gba(c, replay, log):
    """Our own engine for it."""
    build = WORK / "build" / (c["name"] + ("-replay" if replay else ""))
    shutil.rmtree(build, ignore_errors=True)
    run([sys.executable, HERE / "gba/pack.py", original(log), build], log)
    replay_header(build / "replay_keys.h")
    docker(c["toolchain"], f"sh consoles/gba/build.sh /src/{build.relative_to(ROOT)}", log, env=["BTF_REPLAY=1"] if replay else ())
    return build / c["product"]


def amiga(c, replay, log):
    """Our own engine for it: a hard disk that starts the game."""
    build = WORK / "build" / (c["name"] + ("-replay" if replay else ""))
    shutil.rmtree(build, ignore_errors=True)
    run([sys.executable, HERE / "amiga/pack.py", original(log), build], log)
    replay_header(build / "replay_keys.h")
    docker(c["toolchain"], f"sh consoles/amiga/build.sh /src/{build.relative_to(ROOT)}", log, env=["BTF_REPLAY=1"] if replay else ())
    return build / c["product"]


def amiga500(c, replay, log):
    """The same engine for the first Amigas, on three disks that start without the system. Packing takes the lz4 program."""
    build = WORK / "build" / (c["name"] + ("-replay" if replay else ""))
    shutil.rmtree(build, ignore_errors=True); build.mkdir(parents=True)
    replay_header(build / "replay_keys.h")
    run([sys.executable, HERE / "amiga/pack.py", original(log), build, build / "replay_keys.h", "280000", "310000"], log)
    run([sys.executable, HERE / "amiga/floppy.py", "data", build], log)
    docker(c["toolchain"], f"sh consoles/amiga/build_floppy.sh /src/{build.relative_to(ROOT)}", log, env=["BTF_REPLAY=1"] if replay else ())
    disks = sorted(build.glob("disk?.adf")); (build / "game.m3u").write_text("".join(f"{d.name}\n" for d in disks))
    with zipfile.ZipFile(build / "game.zip", "w", zipfile.ZIP_DEFLATED) as z:
        for i, d in enumerate(disks, 1): z.write(d, f"beyond-the-fissure-disk{i}.adf")
    fixed_zip(build / "game.zip")
    return build / c["product"]


def jaguar(c, replay, log):
    """Our own engine for it. Its sound and graphics processors have an assembler of their own; the rest is the Mega Drive's compiler."""
    build = WORK / "build" / (c["name"] + ("-replay" if replay else ""))
    shutil.rmtree(build, ignore_errors=True)
    run([sys.executable, HERE / "jaguar/pack.py", original(log), build], log)
    replay_header(build / "replay_keys.h")
    for chip, name in ("dsp", "sound"), ("gpu", "lines"):
        docker(c["toolchain"], f"/opt/vbccdev/bin/vasmjagrisc_madmac -quiet -Fbin -m{chip} -o /src/{build.relative_to(ROOT)}/{name}.bin consoles/jaguar/{name}.s", log)
    docker(sega_compilers(log), f"sh consoles/jaguar/build.sh /src/{build.relative_to(ROOT)}", log, env=["BTF_REPLAY=1"] if replay else ())
    return build / c["product"]


def pico8(c, replay, log):
    """Our own engine for it: the cartridges in a zip. The web version needs PICO-8 itself, which is not free: $PICO8 says where it is."""
    build = WORK / "build" / (c["name"] + ("-replay" if replay else ""))
    shutil.rmtree(build, ignore_errors=True)
    run([sys.executable, HERE / "pico8/pack.py", original(log), build] + ([ROOT / "tests/nes/play.keys"] if replay else []), log)
    if replay: return build / "fissure.p8"
    carts = sorted(build.glob("*.p8"), key=lambda f: (len(f.name), f.name))
    def zipped(name, files):
        with zipfile.ZipFile(build / name, "w") as z:
            for f in files: i = zipfile.ZipInfo(f"beyond-the-fissure/{f.name}"); i.compress_type = zipfile.ZIP_DEFLATED; z.writestr(i, f.read_bytes())
        fixed_zip(build / name)
    zipped(c["product"], carts)
    if PICO8.exists():
        (build / "home").mkdir()
        run([PICO8, "-home", build / "home", "-root_path", build, "fissure.p8", "-export", "index.html " + " ".join(f.name for f in carts[1:])], log, cwd=build)
        zipped("web.zip", [build / "index.html", build / "index.js"])
        DIST.mkdir(parents=True, exist_ok=True)
        shutil.copy(build / "web.zip", DIST / f"beyond-the-fissure-{VERSION}-{c['name']}-web.zip")
    return build / c["product"]


def saturn(c, replay, log):
    """Our own engine for it."""
    build = WORK / "build" / (c["name"] + ("-replay" if replay else ""))
    shutil.rmtree(build, ignore_errors=True)
    run([sys.executable, HERE / "saturn/pack.py", original(log), build], log)
    replay_header(build / "replay_keys.h")
    for f in ("main.c", "Makefile"): shutil.copy(HERE / "saturn" / f, build)
    docker(c["toolchain"], "make", log, work=f"/src/{build.relative_to(ROOT)}", env=["BTF_REPLAY=1"] if replay else ())
    iso = build / "game.iso"; d = bytearray(iso.read_bytes())
    when = datetime.datetime.fromtimestamp(int(EPOCH), datetime.timezone.utc); stamp = bytes((when.year - 1900, when.month, when.day, 0, 0, 0, 0))
    root = struct.unpack(">I", d[32768 + 162:32768 + 166])[0] * 2048 # the files' dates are those of the build: in the list of files, and where the disc names that list
    d[32768 + 156 + 18:32768 + 156 + 25] = stamp
    while d[root]: d[root + 18:root + 25] = stamp; root += d[root]
    iso.write_bytes(d)
    return build / c["product"]


def snes(c, replay, log):
    """Our own engine for it."""
    image = "btf-snes"
    if subprocess.run(["docker", "image", "inspect", image], capture_output=True).returncode:
        run(["docker", "build", "-t", image, HERE / "toolchains/snes"], log)
    build = WORK / "build" / (c["name"] + ("-replay" if replay else ""))
    shutil.rmtree(build, ignore_errors=True)
    build.mkdir(parents=True)
    replay_header(build / "replay_keys.h")
    run([sys.executable, HERE / "snes/pack.py", original(log), build, build / "replay_keys.h"] + (["plain"] if c.get("plain") else []), log)
    docker(image, f"sh consoles/snes/build.sh /src/{build.relative_to(ROOT)}", log, env=["BTF_REPLAY=1"] * replay + ["PLAIN=1"] * bool(c.get("plain")))
    return build / c["product"]


def sega32x(c, replay, log):
    image = sega_compilers(log)
    build = fresh(c, replay, log)
    data_into(build / "data", log)
    replay_header(build / "port/replay_keys.h")
    docker(image, "JOBS=4 bash build.sh", log, f"/src/{build.relative_to(ROOT)}", ["BTF_REPLAY=1"] if replay else ())
    return build / c["product"]


def with_make(c, replay, log):
    """The two consoles that had a build of their own before this list."""
    if replay: raise RuntimeError("has no replay build")
    run(["make", c["name"]], log, cwd=ROOT)
    return ROOT / c["product"]


def threedo(c, replay, log):
    """Our own engine for it, with the console's own kit: its compiler, libraries and system files are 3DO's, and nobody gives a licence for them."""
    kit, image = fetch(c, log), "btf-3do"
    run(["docker", "build", "-q", "-t", image, HERE / "toolchains/3do"], log)
    build = WORK / "build" / (c["name"] + ("-replay" if replay else ""))
    shutil.rmtree(build, ignore_errors=True)
    run([sys.executable, HERE / "3do/pack.py", original(log), build], log)
    replay_header(build / "replay_keys.h")
    docker(image, f"bash consoles/3do/build.sh /src/{kit.relative_to(ROOT)} /src/{build.relative_to(ROOT)}", log, env=["BTF_REPLAY=1"] if replay else ())
    return build / c["product"]


def dos(c, replay, log):
    """Our own engine for a PC of the time, in 16 bits: EGA and VGA, or CGA or coloured text with the pages in the PC's own memory, which leaves less for sound. A zip with the program and a file for every part."""
    ram = {"dos-cga": "cga", "dos-text": "text"}.get(c["name"]); image = "btf-dos"; run(["docker", "build", "-q", "-t", image, HERE / "toolchains/dos"], log)
    build = WORK / "build" / (c["name"] + ("-replay" if replay else "")); shutil.rmtree(build, ignore_errors=True); build.mkdir(parents=True); replay_header(build / "replay_keys.h")
    run([sys.executable, HERE / "dos/pack.py", original(log), build, *(["400000", ram] if ram else ["500000"])], log)
    docker(image, f"sh consoles/dos/build.sh /src/{build.relative_to(ROOT)}", log, env=["BTF_REPLAY=1"] * replay + ["BTF_RAM=1"] * bool(ram) + ["BTF_TEXT=1"] * (ram == "text"))
    with zipfile.ZipFile(build / "game.zip", "w", zipfile.ZIP_DEFLATED) as z:
        for f in [build / {"cga": "FISSCGA.EXE", "text": "FISSTEXT.EXE"}.get(ram, "FISSURE.EXE"), *sorted(build.glob("PART?.DAT"))]: z.write(f, f.name)
        z.writestr("README.TXT", (HERE / (f"dos/readme-{ram}.txt" if ram else "dos/readme.txt")).read_text().replace("\n", "\r\n"))
    fixed_zip(build / "game.zip")
    return build / c["product"]


def sms(c, replay, log):
    """Our own engine for the Game Gear and the Master System. The scripts become programs that call the engine, so it is compiled first for its addresses."""
    image = "btf-sms"; run(["docker", "build", "-q", "-t", image, HERE / "toolchains/sms"], log); model = "gg" if c["product"].endswith(".gg") else "sms"
    build = WORK / "build" / (c["name"] + ("-replay" if replay else "")); shutil.rmtree(build, ignore_errors=True); build.mkdir(parents=True); replay_header(build / "replay_keys.h")
    run([sys.executable, HERE / "sms/asm.py", build / "start.s"], log); names = "-"; there = f"/src/{build.relative_to(ROOT)}"
    for _ in range(2):
        run([sys.executable, HERE / "sms/pack.py", original(log), build, build / "replay_keys.h", names, model] + ["replay"] * replay, log); names = build / "engine.noi"
        docker(image, f"sh consoles/sms/build.sh {there} " + " ".join(["-DGAME_GEAR"] * (model == "gg") + ["-DBTF_REPLAY"] * replay), log)
    run([sys.executable, HERE / "sms/cartridge.py", build, build / c["product"]], log)
    return build / c["product"]


def gbc(c, replay, log):
    """Our own engine for the Game Boy Color, made like the Game Gear's."""
    image = "btf-sms"; run(["docker", "build", "-q", "-t", image, HERE / "toolchains/sms"], log)
    build = WORK / "build" / (c["name"] + ("-replay" if replay else "")); shutil.rmtree(build, ignore_errors=True); build.mkdir(parents=True); replay_header(build / "replay_keys.h")
    run([sys.executable, HERE / "gbc/asm.py", build / "start.s"], log); names = "-"; there = f"/src/{build.relative_to(ROOT)}"
    for _ in range(2):
        run([sys.executable, HERE / "gbc/pack.py", original(log), build, build / "replay_keys.h", names] + ["replay"] * replay, log); names = build / "engine.noi"
        docker(image, f"sh consoles/gbc/build.sh {there} " + " ".join(["-DBTF_REPLAY"] * replay), log)
    run([sys.executable, HERE / "gbc/cartridge.py", build, build / c["product"]], log)
    return build / c["product"]


def nes2(c, replay, log):
    """Our own second engine for the NES. The recorded run says which shapes and colours are worth the room."""
    build = WORK / "build" / (c["name"] + ("-replay" if replay else "-game")); build.mkdir(parents=True, exist_ok=True); replay_header(build / "replay_keys.h")
    run([sys.executable, HERE / "nes2/build.py", original(log), build, build / "replay_keys.h", ROOT / ".dev/blog-inputs/trace.gz", build / c["product"]] + ["replay"] * replay, log)
    return build / c["product"]


def nes3(c, replay, log):
    """The NES as a NES: the scripts as programs, and every picture made into tiles beforehand. The recorded run and players at random say which there are."""
    build = WORK / "build" / (c["name"] + ("-replay" if replay else "-game")); build.mkdir(parents=True, exist_ok=True); replay_header(build / "replay_keys.h")
    run([sys.executable, HERE / "nes3/make.py", original(log), build, build / "replay_keys.h", build / c["product"]] + ["replay"] * replay, log)
    return build / c["product"]


KINDS = {"nes2": nes2, "nes3": nes3, "dos": dos, "sms": sms, "gbc": gbc, "3do": threedo, "nes": with_make, "chgame": with_make, "gba": gba, "pico8": pico8, "amiga": amiga, "amiga500": amiga500, "jaguar": jaguar, "saturn": saturn, "snes": snes, "megadrive": megadrive, "32x": sega32x, "sdl": sdl, "native": native, "n64": n64, "ds": ds, "ps1": ps1}


def fixed_zip(path):
    """The same zip with the date fixed; the Vita's packer writes the time of day."""
    with zipfile.ZipFile(path) as z: files = [(i.filename, i.compress_type, z.read(i)) for i in z.infolist()]
    with zipfile.ZipFile(path, "w") as z:
        for name, kind, data in files:
            i = zipfile.ZipInfo(name, datetime.datetime.fromtimestamp(int(EPOCH), datetime.timezone.utc).timetuple()[:6]); i.compress_type = kind
            z.writestr(i, data)


def build(name, replay=False):
    c = dict(LIST[name], name=name)
    (WORK / "logs").mkdir(parents=True, exist_ok=True)
    logname = WORK / "logs" / f"{name}{'-replay' if replay else ''}.log"
    with open(logname, "w") as log:
        try:
            made = KINDS[c["kind"]](c, replay, log)
            if not made.exists(): raise RuntimeError(f"{made} was not made")
        except Exception as e:
            log.write(f"\n{e}\n")
            return name, None, f"FAILED, see {logname.relative_to(ROOT)}"
    if replay: return name, made, "replay build"
    DIST.mkdir(parents=True, exist_ok=True)
    out = DIST / f"beyond-the-fissure-{VERSION}-{name}{made.suffix}"
    shutil.copy(made, out)
    extra = made.with_suffix(".cue")
    if made.suffix in (".bin", ".iso") and extra.exists():
        out.with_suffix(".cue").write_text(extra.read_text().replace(made.name, out.name))
    digest = hashlib.sha256(out.read_bytes()).hexdigest()
    f = HERE / "results" / f"{name}.json"
    result = json.loads(f.read_text()) if f.exists() else {}
    if result.get("sha256") != digest: result = {} # other bytes: what was checked before says nothing about these
    result.update(version=VERSION, source=source(), built=datetime.datetime.now().strftime("%Y-%m-%d %H:%M"), file=out.name, size=out.stat().st_size, sha256=digest)
    f.parent.mkdir(exist_ok=True)
    f.write_text(json.dumps(result, indent=1) + "\n")
    return name, out, f"{out.stat().st_size:,} bytes  {digest[:12]}"


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--replay", action="store_true")
    ap.add_argument("--with", dest="extra", action="append", default=[], metavar="FILE", help="take FILE from the working tree, not from the last commit")
    ap.add_argument("names", nargs="*")
    a = ap.parse_args()
    WITH.extend(a.extra)
    changed = subprocess.run(["git", "diff", "--name-only", "HEAD", "--", "src", "data"], cwd=ROOT, capture_output=True, text=True).stdout.split()
    left_out = [f for f in changed if f not in WITH]
    if left_out: print("not committed, so not in builds with our own engine: " + ", ".join(left_out), file=sys.stderr)
    names = a.names or [n for n, c in LIST.items() if c.get("kind") in KINDS]
    ok = True
    with cf.ThreadPoolExecutor(4) as pool:
        for name, path, text in pool.map(lambda n: build(n, a.replay), names):
            print(f"{name:10} {text}")
            ok = ok and path is not None
    sys.exit(not ok)
