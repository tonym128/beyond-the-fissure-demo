# Beyond the Fissure (1.0.0) — Demo Binary Distribution

This is the playable **demo** distribution of *Beyond the Fissure*, an
independent homage to Éric Chahi's *Another World*, built on a clean-room
implementation of its virtual machine and ported across desktop, web, mobile,
and classic consoles.

**Important notes**
- None of the console builds has been tested on real console hardware yet; all
  results below come from emulators (measured on the full 1.0.0 builds).
- No console BIOS files, proprietary firmware, copyrighted ROMs, or 1991 demo
  executables are included.
- The **3DO** build is intentionally excluded from distribution because 3DO
  discs require proprietary 3DO system files/libraries with no distribution licence.
- *PlayStation Vita*, *Nintendo Switch*, and *Wii U* builds are compiled only
  and have not yet been started in an emulator or on hardware.

## Folder layout

- `pc/` — Windows executable, Linux binary (`chmod +x` before running), and Web (HTML5) build.
- `mobile/` — Android APK and OUYA APK.
- `data/` — Demo game data packages for the 1991 DOS demo program (`dos-data.zip`)
  and external *Another World* engines such as `rawgl` (`engine-data.zip`), plus
  the GPL source for the Nintendo DS engine (`ds-source.zip`).
- `console/` — Console and retro computer demo binaries grouped by generic
  emulator platform name, named and ready for direct loading in emulators.

## Console builds & tested emulators

| Folder | Platform | File(s) | Tested emulator(s) | Notes |
|---|---|---|---|---|
| `console/3ds/` | Nintendo 3DS | `Beyond the Fissure Demo.3dsx` | Azahar | For Homebrew Launcher; sound needs a dumped `dspfirm.cdc`. |
| `console/amiga500/` | Amiga 500 | `Beyond the Fissure Demo.adf` | PUAE (A500, PAL, AROS Kickstart) | Single self-booting floppy disk (~10 fps). |
| `console/amiga1200/` | Amiga 1200 | `Beyond the Fissure Demo.hdf` | PUAE (A1200, PAL, AROS Kickstart) | Plain A1200 with 2 MB. Joystick port 2 or arrows + Space. |
| `console/chgame/` | CHGame | `BeyondTheFissureDemo.chgame` | CHGame emulator | Verified state-by-state against PC on the full build. |
| `console/dos/` | DOS (VGA/EGA, CGA, Text) | `beyond-the-fissure-demo-1.0.0-dos*.zip` | DOSBox Pure (VGA, EGA, CGA) | Unpack and run `FISSURE`, `FISSCGA`, or `FISSTEXT`. |
| `console/dreamcast/` | Sega Dreamcast | `Beyond the Fissure Demo.cdi` | Flycast (`reicast_emulate_framebuffer=enabled`) | Self-booting disc image. |
| `console/gamecube/` | Nintendo GameCube | `Beyond the Fissure Demo.dol` | Dolphin | |
| `console/gamegear/` | Sega Game Gear | `Beyond the Fissure Demo.gg` | Genesis Plus GX | 160x100 scaled view. |
| `console/gba/` | Game Boy Advance | `Beyond the Fissure Demo.gba` | mGBA | 240x150 view. A/R acts, B/Up jumps. |
| `console/gbc/` | Game Boy Color | `Beyond the Fissure Demo.gbc` | mGBA, SameBoy | GBC only (MBC5). B acts, A/Up jumps. |
| `console/jaguar/` | Atari Jaguar | `Beyond the Fissure Demo.j64` | Virtual Jaguar (PAL, BIOS disabled) | A/B acts, C/Up jumps. |
| `console/mastersystem/` | Sega Master System | `Beyond the Fissure Demo.sms` | Genesis Plus GX | 160x100 centred in 64 colours. |
| `console/megadrive/` | Sega Mega Drive / Genesis | `Beyond the Fissure Demo.gen` | PicoDrive, Genesis Plus GX | A/B acts, C/Up jumps. |
| `console/n64/` | Nintendo 64 | `Beyond the Fissure Demo.z64` | ParaLLEl N64 (angrylion) | Also booted in gopher64 with sound. |
| `console/nds/` | Nintendo DS | `Beyond the Fissure Demo.nds` | DeSmuME | Engine source (GPL) in `data/beyond-the-fissure-demo-1.0.0-ds-source.zip`. |
| `console/nes/` | NES (v3) | `Beyond the Fissure Demo.nes` | Mesen | MMC5, 1 MB PRG + 1 MB CHR, battery save. |
| `console/pico8/` | PICO-8 | `beyond-the-fissure-demo/fissure.p8` (+7 data carts) | PICO-8, Chromium | Run `fissure.p8`; also includes the packed `.zip`. |
| `console/ps1/` | PlayStation | `Beyond the Fissure Demo.cue` + `.bin` | PCSX-ReARMed, SwanStation | Always load the `.cue` file. |
| `console/ps2/` | PlayStation 2 | `Beyond the Fissure Demo.elf` | PCSX2 | **Requires your own PS2 BIOS.** |
| `console/psp/` | PlayStation Portable | `EBOOT.PBP` | PPSSPP | |
| `console/saturn/` | Sega Saturn | `Beyond the Fissure Demo.cue` + `.iso` | Yabause (`yabause_numthreads=1`) | Always load the `.cue` file. |
| `console/sega32x/` | Sega 32X | `Beyond the Fissure Demo.32x` | PicoDrive | Requires Mega Drive + 32X emulation. |
| `console/snes/` | Super Nintendo | `Beyond the Fissure Demo (SA-1).sfc`, `Beyond the Fissure Demo (Plain).sfc` | Snes9x, bsnes | SA-1 runs smoother; plain cartridge runs ~18 fps. |
| `console/switch/` | Nintendo Switch | `Beyond the Fissure Demo.nro` | Not yet tested | Experimental: compiled only, never started. |
| `console/vita/` | PlayStation Vita | `Beyond the Fissure Demo.vpk` | Not yet tested | Experimental: compiled only, never started. |
| `console/wii/` | Nintendo Wii | `Beyond the Fissure Demo.dol` | Dolphin | Hold Wii Remote sideways: 1 acts, 2 jumps. |
| `console/wiiu/` | Nintendo Wii U | `Beyond the Fissure Demo.wuhb` | Not yet tested | Experimental: compiled only, never started. |
| `console/xbox/` | Xbox (original) | `Beyond the Fissure Demo.iso` | xemu | **Requires your own MCPX + BIOS.** Note: xemu 0.8.141 is silent with nxdk builds unless launched with `-audio driver=wav,path=FILE` (xemu issue #1529). |

## Credits & disclaimer

*Beyond the Fissure* is an independent project and is not connected with or
endorsed by Éric Chahi or the owners of *Another World*.
