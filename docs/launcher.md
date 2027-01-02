# The launcher

`src/native` builds one program, `dune2`. Its launcher finds the player's files,
shows the menu and starts one of four engines:

| Engine | In the menu | What it is |
|---|---|---|
| `classic100` | 1.0.0 | the program of version 1.0 |
| `classic107` | 1.0.7 | the program of version 1.07 |
| `classic107plus` | 1.0.7+ | `classic107` with corrected files and two options, see [classic107plus.md](classic107plus.md) |
| `enhanced` | Enhanced | a match against the computer, see [ENHANCED.md](../ENHANCED.md) |

Enhanced first shows a page for the match: the map, which is random or one of eight, a
line for you and for each of one to three computer players with the house, how well it
plays and the team, the credits at the start, what happens to explored ground, and
whether there are sandworms. The launcher remembers the choices. In the match Esc, F10 or MENU opens its menu, to save,
load, begin again or leave, and to set the music, the sound and the speed; F5
saves and F9 loads at once. F1 shows the help, and F2 text about the match and
what is selected. LOAD on the launcher's page goes on with a saved match too. The
build also makes it as a program of its own, `enhanced`, with options for tests.

    dune2                       asks for the folder of the game once, then the menu
    dune2 --link DIR            name the folder and remember it
    dune2 --game DIR            this time only
    dune2 --engine classic100   without the menu
    dune2 --help                all options

## Two engines in one program

Both versions define nearly the same 1800 names. The build compiles every file of
an engine with a header that gives each name a prefix (`dos/engines.cmake`,
`dos/engine_names.py`).

The original was made to end with its process and keeps its state in static
variables. The objects of an engine are therefore linked between two fences
(`host/fence.c`). Before each run `host/embed.c` puts the initial values back, so
a second run starts like the first. The end of the game is a jump out of the
engine.

There is one window. The launcher gives it to the engine and takes it back.
Whoever takes it sets all callbacks, or clears those it has no use for: one that
is left over would run with the data of the other.

Enhanced (`enhanced/play.c`) is written for this. It has no prefix and no fences,
and only its pictures stay in memory from one match to the next.

An engine that needs other code is a further tree of source, a table of
adaptations, one line `add_translated_engine` in `CMakeLists.txt` and a row in
`app/engines.c`.

## The player's files

The launcher (`app/store.c`) reads the 13 archives into memory and compares them
with the SHA-256 of versions 1.0 and 1.07, English. It never writes into the
player's folder. A folder with a missing, changed or mixed archive is refused
with the reason.

One folder is enough for all versions. Six archives differ between 1.0 and 1.07;
the launcher makes them in memory with one of two patches in
`src/native/patches`, `v100-v107.bin` or `v107-v100.bin`, and checks the result.
`tools/dune2_store_patch.py` made the patches and describes their format;
`store_check.py` makes them again and compares. They hold 12,967 bytes of version
1.07 and 15,596 bytes of 1.0 as they are. `-DDUNE2_V107_PATCH=OFF` and
`-DDUNE2_V100_PATCH=OFF` build without them; then each version needs a folder of
its own.

`DUNE2.EXE` is never read. `DUNE.CFG`, which describes the sound card and mouse
of a DOS computer, is replaced by a fixed one. Other loose files are used as the
DOS game would use them, unchecked: a damaged one can stop the game.

**The music driver.** `ALFX.DRV` in `SOUND.PAK` is machine code for the 8086. It
is not in this repository. Classic and the music of Enhanced use it.
`src/native/sound/alfx.c` is a small interpreter for the instructions that this
driver has, and runs the bytes of the player's file. It can reach the driver, the
sound bank, a stack and the two ports of the FM chip; anything else ends the call.
`alfx_check.py` compares it with an emulator of the processor.

## What it writes

Everything lies beside the program, or in the folder that `--saves` names:

- `second-harvest.cfg`: the folders, the last version, the switches, the match,
  how loud it is;
- `saves/classic100`, `saves/classic107`, `saves/classic107plus`: saved games,
  options and hall of fame under the names of DOS. Folders of the older names
  `stock100` and `stock107` are renamed once;
- `saves/enhanced`: the saved matches, `match-1.save` to `match-8.save`.

## The menu

`app/menu.c` knows the pages and what choosing does; `app/look.c` draws them. The
picture is laid out in points, each a whole number of screen dots, at least 640 by
360 points. The title comes from the player's `INTRO.PAK`; the letters are our own.

A script can drive the menu: `dune2 --rehearse FILE` (`app/rehearse.h`). There each
picture is one tick, so that a slow computer gives the same result.

## The battle behind the menu

It is no film: `classic100` plays a mission of ours in memory, on a thread of its
own (`dos/host/backdrop.c`), and hands out pictures of the battlefield. The three
scenarios are tables of numbers in `backdrop_game.c`; no line of the game's files
is in them. The field is 1024 by 640 pixels, painted 20 times a second; only what
changed is copied and blurred. The camera (`app/backdrop.c`) moves over it with
fractions of a pixel. It takes 5 to 7 % of one processor.

The battle uses the same engine as the game, so `backdrop_stop` has to be called
before an engine is started and before another folder is read.

## Windows

The same `CMakeLists.txt` builds in the UCRT64 shell of MSYS2 (tried with GCC 15).
From WSL this builds, tests and leaves a folder that can be copied to a player:

    python3 tests/native/dos/windows_launcher_check.py --install DIR

`make package` does the same and leaves in `build/package` the archive
`dune2-second-harvest-vVERSION-windows-x64.zip`, with the licences of the libraries and a `.sha256`
beside it. The version is the one in `src/native/CMakeLists.txt`.

The folder holds the program and six libraries of MSYS2 beside it; no Python is
needed. Names of folders with any letters work from Windows 10 version 1903 on.
There is no installer.

The checks play the same scripts as on Linux and get the same pictures and sound
events, without a window or with a hidden one. Not tried there: dropping a folder
from Explorer, Ctrl+V, several monitors.

## What of the original is in the program

The build reads nothing of the game. What is in the program comes from tracked
files:

1. **The program itself.** `src/dune2` and `src/dune2-v107` are the source
   recovered from DUNE2.EXE, and Classic is its translation, with the texts, tables
   and names that DUNE2.EXE holds. This is by far the largest part.
2. **The two patches**, 28 KB of the game's files.
3. **Written by hand after the original's assembly and drivers**: `src/native/dos`.
   One text of a driver is in it word for word, and the ten bytes of `DUNE.CFG`.
4. **Facts**: names, sizes and hashes of files, the letter pairs of the packed
   texts, the numbers and few words of the rules for 1.0.7+.

Not in it: pictures, animations, sounds, music and its driver, fonts, palettes,
the texts of the `.ENG` files, scenarios and scripts. `original_data_check.py`
builds the program from the tracked files alone and searches every installed file
for pieces of the game, 31 bytes and longer. It would not find data written in
another form.
