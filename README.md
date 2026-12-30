# Dune 2: Second Harvest

One program to play *Dune II: The Building of a Dynasty* (Westwood Studios,
1992) on Linux and Windows, as it was and as it could be:

- **Classic** is the original game. Version 1.0.0 and 1.0.7 are the original
  program, translated from its recovered source to run on a modern system.
  1.0.7+ is 1.0.7 with a number of its bugs corrected. The checks compare
  Classic with the DOS game.
- **Enhanced** is a new game with the units, buildings, houses and rules of
  Dune II, in an engine of its own: skirmish on large maps, zoom, selecting
  several units, production queues. It is in development; [ENHANCED.md](ENHANCED.md)
  is the design.

**You need your own copy of the game.** Nothing of its pictures, sounds, texts
or missions is in this repository or in the program. The launcher asks for the
folder at the first start. It must be the English version 1.0 or 1.07; either is
enough for all versions of Classic.

## Build

You need CMake 3.21, Ninja, GCC, Python 3.10 with `pycparser`, and the
libraries GLFW 3.3, GLEW and OpenAL. On Debian or Ubuntu:

    sudo apt install cmake ninja-build gcc pkg-config python3-pycparser \
        libglfw3-dev libglew-dev libopenal-dev
    make

If your `python3` is not the one of the system (pyenv, a virtual environment),
`python3 -m pip install pycparser` puts the module there. This makes two programs in `build/app`:

| Program | What it is | Start it with |
|---|---|---|
| `dune2` | the launcher, with Classic | `make run` |
| `enhanced` | Enhanced, not yet in the menu of the launcher | `make run-enhanced` |

`--help` lists the options of each. On Windows the same `src/native/CMakeLists.txt`
builds in the UCRT64 shell of MSYS2; [docs/launcher.md](docs/launcher.md)
has the details.

## What is where

| Folder | Contents |
|---|---|
| `src/native/app` | the launcher: menu, the player's files, settings, the battle behind the menu |
| `src/native/enhanced` | Enhanced: rules, view, computer opponent |
| `src/native/dos` | Classic: what stands in for DOS, the hardware and the original's assembly |
| `src/native/platform`, `ui`, `sound`, `assets` | shared: window, drawing, FM driver, file formats |
| `src/dune2`, `src/dune2-v107` | the recovered source of the original; the build translates it into Classic |
| `tests/native` | the checks |
| `tests/dune2/play_session` | sessions played in the DOS game, which the checks play again |
| `tools` | the translator (`dune2_port_*.py`) and helpers of the checks |
| `docs` | notes; start with [docs/README.md](docs/README.md) |

`src/dune2` and `src/dune2-v107` are copies from the decompilation of the game,
a project of its own. **Do not change them here.** Corrections of the source
belong there and are copied over. (Here `include/text.h` leaves out the game's
texts, which the decompilation quotes in comments.) What Classic needs to be different is in
`src/native/dos/adaptations.json`, each change with its reason.

## Checks

| Command | What it does | Time |
|---|---|---|
| `make test` | the launcher, Enhanced, and Classic against its own stored results | 2 minutes |
| `make test-all` | also Classic against the original; run it before a push | 15 minutes |

The checks look for the game in `binaries/`, which git ignores:

    binaries/game-v1.0/                 the files of version 1.0
    binaries/Dune-II-The-Building-of-a-Dynasty_DOS_EN.zip
    binaries/Dune-II-The-Building-of-a-Dynasty_Patch_DOS_EN_Official-107-Patch.zip

A check that lacks something says so and counts as not run. For all of them you
also need:

- DOSBox 0.74, Xvfb, xdotool, gdb, and Python's `unicorn`, `capstone` and `Pillow`;
- Borland C++ 3.1 in `toolchain/BC`, or in the folder that `DOS_TOOLCHAIN` names.
  `make original` builds both versions of `DUNE2.EXE` with it and stops if one
  differs from the original;
- for the Windows checks MSYS2, from WSL;
- recordings of the DOS game. They are too large for the repository; the
  variables `DUNE2_DOS_REFERENCES`, `DUNE2_SOUND_RECORDINGS`,
  `DUNE2_SCROLL_REFERENCES` and `DUNE2_PIN_REFERENCES` name their folders
  ([docs/classic.md](docs/classic.md), Checks).

`python3 tests/native/dos/run_all.py --help` explains how to run single checks or
only those that a change affects.

## Where this comes from

This repository was split off from `dune2-decompilation` on 30 December 2026, at
commit `d592fffd` of its branch `enhanced`. The history up to then, the first,
handwritten port and the work of the decompilation are there.

## Legal

Dune II and its code belong to their copyright holders. This is an unofficial
project with no connection to them. `src/dune2`, `src/dune2-v107` and what is
translated from them are a reconstruction of the original program. Two patches
in `src/native/patches`, which make one version of the game's files from the
other, hold 28 KB of those files; `-DDUNE2_V107_PATCH=OFF -DDUNE2_V100_PATCH=OFF`
leaves them out of the program. [docs/launcher.md](docs/launcher.md)
lists what of the original is in the program.

The FM chip is emulated by [Nuked OPL3](src/native/vendor/nuked-opl3/README.md)
(LGPL 2.1 or later).
