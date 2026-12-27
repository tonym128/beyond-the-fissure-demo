# Building for consoles

- `consoles.json`: the list. For each console the engine and its commit, the toolchain and its digest, and the emulators.
- `build.py`: builds. The game comes from the last commit, never from work in progress; `--with FILE` takes one file from
  the working tree, to try a change. The date inside the files is fixed, so the same source gives the same bytes.
- `patches/`: what is changed in the engines of others. Their own pictures, sounds and data are left out (`drop`).
- `gba/`, `megadrive/`, `saturn/`, `snes/`, `pico8/`: engines of our own, written for these consoles. `snes/` makes two cartridges, with the SA-1 chip and without.
- `3do/`: ours too, but on the console's own kit ([3do-devkit](https://github.com/trapexit/3do-devkit)): the compiler, the libraries and the system files on the disc
  are 3DO's. No licence for them has been found, so none of them are in this repository; `build.py` fetches the kit. The cel engine draws the shapes.
- `bake.py`, `uses.cpp`, `shapes.py`: for consoles too slow to draw everything while playing. They draw the game's shapes when the
  cartridge is made, count from the recorded playthrough, and from random departures from it, how often each is drawn, and choose which are worth their space. How a ready
  shape looks is in `snes/ready.py` and `megadrive/ready.py`. If the playthrough changes, so do these cartridges.
- `megadrive/z80.py`: writes the Mega Drive's sound driver; `megadrive/test_z80.py` runs it without a console and checks every sample.
- `sdl/`: the program for consoles with SDL2, around our own engine.
- `native/`: the same for the Dreamcast and the 3DS, which our engine talks to directly.
- `pico8/`: the program, in Lua, and 30 cartridges of data, as one holds so little. The web version and the tests need PICO-8 itself, which is not free:
  `PICO8=/path/to/pico8`. `web.mjs` plays the web version in Chromium.
- `xemu/`: runs xemu in a container, for the Xbox. In `.dev/consoles/xemu` it wants `x/` (xemu's AppImage, unpacked with `--appimage-extract`), `hdd/xbox_hdd.qcow2`
  (xemu's own empty disk) and `bios/` with the console's `mcpx_1.0.bin` and `Complex_4627.bin`.
- `check.py`: plays the builds in emulators and compares them with the PC version. `lr.py` runs one emulator without a window.
- `results/`: what was built and measured. `status.py` makes [docs/CONSOLES.md](../docs/CONSOLES.md) out of it.

`check.py` needs libretro cores in `.dev/consoles/cores/` (https://buildbot.libretro.com) and their support files in
`.dev/consoles/system/`. It says nothing about real consoles.

The version is in `VERSION`. Raise it for a release, build, test, commit, and tag that commit `v` and the version.

## Engines

- Nintendo 64: [another_64](https://github.com/tonym128/another_64), on libdragon.
- Nintendo DS: [AnotherWorld-DS](https://github.com/wavemotion-dave/AnotherWorld-DS); its terms are in `copying.txt` there.
- PlayStation: [rawpsx](https://github.com/fgsfdsfgs/rawpsx), with PSn00bSDK; its terms are in `LICENSE` there.
- Sega 32X: [AnotherWorld32X](https://github.com/MicroNut99/AnotherWorld32X), after rawgl.
- Mega Drive: our own, on [SGDK](https://github.com/Stephane-D/SGDK).
- Game Gear, Master System: our own, one engine (`sms/`): every shape is drawn beforehand and the scripts are turned into Z80 code.
- Game Boy Advance, Super Nintendo, PICO-8: our own. Saturn: our own, on [libyaul](https://github.com/yaul-org/libyaul).
- The others: our own engine, a port of [rawgl](https://github.com/cyxx/rawgl) by Gregory Montoir.
