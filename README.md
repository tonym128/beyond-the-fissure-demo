# Beyond the Fissure — Demo & Engines

Public repository containing:
- **Playable demo ROMs and binaries** for desktop, web, mobile, and classic consoles (prologue, Stage 1, and end card)
- **Full source code for every game engine we wrote** across all environments
- **A repeatable build process** to rebuild the engines against the included demo data
- **Our compiled Linux binaries** (`bin/btf-desktop`, `bin/btf-headless`)
- **Redistributable Linux libretro emulator cores** (GPL / MPL / MIT) with license documentation and a helper script for the remaining cores

> **No game source code is included.** All level/stage generators, story scripts, asset compilers, storyboard files, and full-game data remain private. Only the engine source code and the compiled demo data/ROMs are published here.

## Links

- **Full game (itch.io):** https://tonym128.itch.io/beyond-the-fissure
- **Release article:** https://tonym128.github.io/beyond-the-fissure
  ([full URL](https://tonym128.github.io/2026/12/26/beyond-the-fissure.html))

## Repository Layout

| Path | Contents |
| --- | --- |
| `demo/` | Ready-to-run demo ROMs, executables, web/mobile builds, and `SHA256SUMS.txt` (see [demo/DEMO_FILES.md](demo/DEMO_FILES.md)) |
| `bin/` | Pre-built native Linux binaries of our engine (`btf-desktop`, `btf-headless`) |
| `src/engine/`, `src/hal/`, `include/` | Core C++ VM, polygon rasterizer, resource loader, sound mixer, and HAL |
| `src/desktop/`, `src/headless/` | SDL2 desktop player and headless VM runner |
| `src/neural/` | Neural/HD renderer engine source *(no proprietary NVIDIA DLLs or paintings included)* |
| `consoles/` | All custom console/computer engines (`amiga`, `dos`, `gba`, `gbc`, `jaguar`, `megadrive`, `nes2`, `nes3`, `pico8`, `saturn`, `sms`, `snes`, `3do`), SDL2/native wrappers (`sdl`, `native`), and patches for third-party engines (`patches/`) |
| `chgame/` | CHGame / ESP32 engine source (`BeyondTheFissure/`), demo data (`BTFDEMO.DAT`), and PICO-8 carousel |
| `data/` | Compiled demo game data (`memlist.bin`, `bank*`) — prologue + Stage 1 + end card only |
| `data-original/` | Demo data converted to standard *Another World* engine format |
| `tools/` | Pure build/packing helpers (`embed_data.py`, `port_to_original.py`, `strips.py`) and demo-only palette JSONs |
| `tests/nes/` | Demo-only recorded input files (`play.keys`, `deaths.keys`) used by reproducible console builds |
| `packaging/` | Docker, native, macOS, web, and Android build scripts |
| `emulators/` | Redistributable Linux x86_64 libretro cores, [LICENSES.md](emulators/LICENSES.md), and `fetch_cores.sh` |

## Quick Start

### Run the included Linux demo
```bash
./bin/btf-desktop
# Or run the standalone single-file demo build:
./demo/pc/beyond-the-fissure-demo-1.0.0-linux
```

### Verify all demo ROM checksums
```bash
make verify-demo
```

### Rebuild our native engines from source
Requires `g++` and `SDL2` development libraries (`libsdl2-dev`).
```bash
make all        # builds bin/btf-desktop and bin/btf-headless against data/
make run        # launches bin/btf-desktop
make run-headless
```

### Repeatable cross-platform builds
```bash
make linux      # Docker: dist/beyond-the-fissure-linux
make windows    # Docker: dist/beyond-the-fissure-windows.exe
make web        # Emscripten: dist/web/game.js (+ game.wasm)
make consoles CONSOLES="gba gbc snes megadrive"
```
Console builds use pinned Docker toolchains and fixed timestamps in `consoles/build.py` so the same source produces identical bytes. See [consoles/README.md](consoles/README.md) for details on each engine.

### Fetch additional emulator cores
Most GPL/MPL/MIT Linux libretro cores are bundled in `emulators/cores/`. To download cores with non-commercial licenses (`genesis_plus_gx`, `picodrive`, `snes9x`) from the official libretro buildbot:
```bash
make fetch-emulators
```
No console BIOS files, proprietary firmware, commercial software (PICO-8), or 3DO system files are included. See [emulators/LICENSES.md](emulators/LICENSES.md).

## Disclaimer

*Beyond the Fissure* is an independent homage to *Another World* and is not affiliated with or endorsed by Éric Chahi or the owners of *Another World*.
