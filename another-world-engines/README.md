# Another World — Standalone Engines & Core C++ VM

This folder groups our **core C++ VM engine** (with the original 1991 DOS *Another World*
`kMemListParts` resource table restored) alongside every **first-of-its-kind** *Another World*-style
engine/mode we wrote where no prior official or community port existed.

> **No game data is included in this folder.** Supply your own legally obtained 1991
> *Another World* / *Out of This World* data files (`memlist.bin` and `bank*`).

## Included engines

| Folder | Target | Notes |
| --- | --- | --- |
| `core/` | Desktop / Headless C++ VM | Core VM, polygon rasterizer, sound mixer, HAL, SDL2 player, and headless runner. Uses the original 1991 DOS `kMemListParts` table (`0x14`–`0x2B`, `0x7D`–`0x7F`), copy-protection bypass for part `16000`, and `fixUpPalette_changeScreen` quirks. |
| `sms/` | Sega Master System & Game Gear | 160×100 pre-rendered shapes + scripts compiled to Z80 code. No official or prior native engine port existed. |
| `chgame/` | CHGame (ESP32 handheld) | Low-RAM engine written specifically for the CHGame handheld. |
| `dos/` | DOS CGA & 80×50 coloured text | 4-color dithered CGA and 80×50 coloured text modes (plus VGA/EGA). The original 1991 DOS release only supported EGA/VGA. |
| `snes/` | Super Nintendo (SA-1) | SA-1 coprocessor engine (plus plain cartridge build). The 1992 SNES release used a plain cartridge. |
| `neural/` | Neural / HD Renderer | Custom Vulkan/compute renderer source *(no proprietary NVIDIA DLLs or paintings included)*. |
| `nes2/` | NES (MMC5, real-time 6502) | Custom 6502/MMC5 engine (160×96, ~76% speed). |
| `nes3/` | NES (MMC5, pre-rendered tiles) | Pre-rendered tile + 6502-compiled-script engine (1 MB PRG + 1 MB CHR, ~96% speed). *(`audio3.py` is trimmed to demo-only music/SFX in this repo.)* |
| `emulators/` | Redistributable libretro cores | Symlinks to `bsnes_libretro.so`, `dosbox_pure_libretro.so`, and `mesen_libretro.so` in `../../emulators/cores/`, plus instructions for fetching `genesis_plus_gx` (SMS/Game Gear). |

## Build the C++ core

Requires `g++` and SDL2 development libraries (`libsdl2-dev`).

```bash
make -C another-world-engines all
# Outputs:
#   another-world-engines/bin/aw-desktop
#   another-world-engines/bin/aw-headless
```

Run `aw-desktop` from a directory containing your own `memlist.bin` and `bank*` files (e.g. `data/`).
*Note: `core/` has been compiled and smoke-tested here, but not yet playtested end-to-end against retail 1991 DOS data files.*

## Disclaimer

This is an independent open-source engine collection and is not affiliated with or endorsed by
Éric Chahi or the owners of *Another World*.
