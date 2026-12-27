# Emulator Cores & Licenses

`emulators/cores/` contains unmodified Linux x86_64 libretro cores downloaded from
the official [libretro buildbot](https://buildbot.libretro.com/nightly/linux/x86_64/latest/)
under GPL, LGPL, MPL, or MIT licenses. No copyrighted console BIOS files or firmware
are included anywhere in this repository.

## Included cores (`emulators/cores/`)

| Core | License | Upstream source | Used for |
| --- | --- | --- | --- |
| `azahar_libretro.so` | GPL-2.0+ | https://github.com/azahar-emu/azahar | Nintendo 3DS |
| `bsnes_libretro.so` | GPL-3.0 | https://github.com/libretro/bsnes-libretro | Super Nintendo (SA-1 & Plain) |
| `desmume_libretro.so` | GPL-2.0 | https://github.com/libretro/desmume | Nintendo DS |
| `dolphin_libretro.so` | GPL-2.0+ | https://github.com/libretro/dolphin | GameCube, Wii |
| `dosbox_pure_libretro.so` | GPL-2.0 | https://github.com/schellingb/dosbox-pure | DOS (VGA, EGA, CGA, Text) |
| `flycast_libretro.so` | GPL-2.0 | https://github.com/flyinghead/flycast | Sega Dreamcast |
| `mesen_libretro.so` | GPL-3.0 | https://github.com/libretro/Mesen | NES |
| `mgba_libretro.so` | MPL-2.0 | https://github.com/libretro/mgba | Game Boy Advance, Game Boy Color |
| `parallel_n64_libretro.so` | GPL-2.0 | https://github.com/libretro/parallel-n64 | Nintendo 64 |
| `pcsx2_libretro.so` | GPL-3.0 | https://github.com/PCSX2/pcsx2 | PlayStation 2 *(requires your own BIOS)* |
| `pcsx_rearmed_libretro.so` | GPL-2.0 | https://github.com/libretro/pcsx_rearmed | PlayStation |
| `ppsspp_libretro.so` | GPL-2.0 | https://github.com/hrydgard/ppsspp | PlayStation Portable |
| `puae_libretro.so` | GPL-2.0 | https://github.com/libretro/libretro-uae | Amiga 500, Amiga 1200 |
| `sameboy_libretro.so` | MIT | https://github.com/LIJI32/SameBoy | Game Boy Color |
| `swanstation_libretro.so` | GPL-3.0 | https://github.com/libretro/swanstation | PlayStation |
| `virtualjaguar_libretro.so` | GPL-3.0 | https://github.com/libretro/virtualjaguar-libretro | Atari Jaguar |
| `yabause_libretro.so` | GPL-2.0 | https://github.com/libretro/yabause | Sega Saturn |

Corresponding source code for every GPL/LGPL/MPL core above is available directly from
its linked upstream repository (and via libretro's buildbot source recipes).

## Not included (fetch locally with `./emulators/fetch_cores.sh`)

These cores carry non-commercial or other redistribution restrictions and are not
committed to this repository:

| Core | Reason not bundled | Used for |
| --- | --- | --- |
| `genesis_plus_gx_libretro.so` | Non-commercial license | Mega Drive, Master System, Game Gear |
| `picodrive_libretro.so` | Non-commercial components | Sega 32X, Mega Drive |
| `snes9x_libretro.so` | Non-commercial license (`bsnes` is bundled instead) | Super Nintendo |

Also not included:
- **PICO-8** (commercial software — purchase from https://www.lexaloffle.com/pico-8.php)
- **xemu** (external Xbox emulator — download from https://xemu.app/; requires your own Xbox MCPX + BIOS)
- **3DO / Opera** (3DO disc images require proprietary 3DO system files with no known redistribution license)
