# Emulators for `another-world-engines/`

To avoid duplicating large binaries in Git, `emulators/cores/` symlinks to the redistributable
Linux x86_64 libretro cores in the repository root (`../../emulators/cores/`):

- **`bsnes_libretro.so`** (GPL-3.0) — Super Nintendo (SA-1 & Plain)
- **`dosbox_pure_libretro.so`** (GPL-2.0) — DOS (VGA, EGA, CGA, 80×50 coloured text)
- **`mesen_libretro.so`** (GPL-3.0) — NES (`nes2/` and `nes3/`)

For **Sega Master System** and **Sega Game Gear**, `genesis_plus_gx_libretro.so` carries a
non-commercial license and is not bundled in Git. Fetch it locally from the repo root with:

```bash
make fetch-emulators
```

See [../../emulators/LICENSES.md](../../emulators/LICENSES.md) for full license details.
