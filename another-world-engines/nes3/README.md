# NES v3

The whole game for the NES, without the polygon engine: MMC5, 1 MB of program, 1 MB of tiles, 32 KB of memory in the cartridge.

## The whole game

The game's own scripts are compiled to programs of the 6502 (`script.py`); nothing is drawn while it runs. When the cartridge is built, the scripts are
played through (the recorded run, and players who press this and that), every picture that comes of it is made into tiles, and the engine looks up
which one is wanted by a hash of the drawing calls.

- `record.cpp`, `record.py` run the scripts and note all that is drawn; `scenery.py` sorts it: backgrounds, layers that move, things in one
  place, sprites, light. `pictures.py` makes tiles and colours of it.
- `lay.py` lays out the cartridge: near-alike tiles are merged until each quarter has room, pictures are stored as commands for a pen.
- `audio3.py` has all music and sounds, written for the chip.
- `engine.s`, `vm.s`, `sound.s` are the engine. Rooms scroll with the hero; films are scaled to the screen's width. The hero and small things are sprites.
- `make.py ORIGINAL WORK KEYS OUT.nes [replay] [part=N]` builds; `replay` puts the recorded run in place of the pad.
- `watch.py` runs it in an emulator, notes speed and pictures that were not known (the nearest one is shown for those), and can press keys at random.

- Another scene is made ready behind the picture (`hold`, `finish_scene`): its tiles go to the page that is not seen, then page, colours and sprites
  change in one frame. The camera leaves the hero 12 dots to each side; in rooms where that
  hides what matters (a tree he has to shoot at the far edge) it looks 56 dots ahead: `camera.py` chooses, by the recorded run. `watch.py ... flash` looks for pictures unlike those before and after.

- The start screen (`start_screen`, pictures from `start_pictures` in `lay.py`) offers to go on at the stage that was reached: the cartridge's battery keeps it.
  After the ending it offers a new game first. The recorded run (`replay`) has no start screen.
- `menu.py` tests that: start, pause, off and on, going on at every stage, back from the ending. `film.py` films the recorded run at its real speed.

This is the NES version of the release: `python3 consoles/build.py nes`, and `python3 release/demo.py build nes` for the demo, which is the same engine with
the demo's data. The first version is `nes1` there, the second `nes2`.

Known: the last room of stage 6 runs at about two thirds of its speed, three rooms of the fourth stage at 83 to 90 %; never tried on a console.

## The first level, drawn by hand

It came before the whole game: 256 KB of program and 512 KB of tiles. A run across the plain with two chasms, and the clearing with the ceratops.

- `art.py` draws the level from the game's own shapes, in three layers: sky, mountains, ground. They lie one above the other and scroll at a quarter,
  half and full speed; interrupts change the scroll at lines of one colour.
- `pack.py` makes tiles, sprites, colours and sounds of it. The colours are chosen by hand (`LOOK`); black is shared by all tiles.
- `game.s` is the game. One nametable is a ring of 32 columns, the leftmost 8 dots are masked. The ceratops is too wide for sprites, so its
  steps are sets of background tiles prepared in advance, painted into the nametable that is not shown.
- `play.py` is the test: one player who hides in the grass and gets through, one who stands up and is run over; every scrolled picture before
  the ceratops comes is compared with the drawing, dot by dot, away from the hero.

`python3 consoles/nes3/build.py WORK OUT.nes`

The sound is written for the chip (`audio.py`): music on the first square wave (melody), the triangle (bass), the cartridge's two square waves (chords)
and the noise (drums); the second square wave belongs to the sounds, which borrow the noise and the triangle while they last. There are a tune for the
title, the plain, the clearing, the charge, a death and the way out.
