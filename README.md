# Dune 2: Second Harvest

![The menu of the launcher, with a battle behind it](docs/images/launcher.png)

One program to play *Dune II: The Building of a Dynasty* (Westwood Studios,
1992) on Linux and Windows, as it was and as it could be:

- **Classic** is the original game. Version 1.0.0 and 1.0.7 are the original
  program, translated from its recovered source to run on a modern system.
  1.0.7+ is 1.0.7 with a number of its bugs corrected. The checks compare
  Classic with the DOS game.
- **Enhanced** is a new game with the units, buildings, houses and rules of
  Dune II, in an engine of its own: skirmish on large maps against one to three
  computer players, each for itself or in teams, on random maps or on one of eight that
  were laid out by hand, with zoom, selecting several units and production queues. It is in
  development; [CHANGELOG.md](CHANGELOG.md) lists what is new in each version, and
  [ENHANCED.md](ENHANCED.md) is the design.

**You need your own copy of the game.** Its pictures, sounds, texts and missions
are not in this repository or in the program. The launcher asks for the folder
at the first start. It must be the English version 1.0 or 1.07; either is enough
for all versions of Classic.

## First start

The launcher has to know where your original game files are before you can play:

1. Start `dune2.exe` (Windows) or `dune2` (Linux).
2. **Drag the folder with your original game files onto the window.** It is the
   folder that has `DUNE.PAK` and the other `.PAK` files in it. If they are in a
   `.zip`, unpack it first.
3. Choose full screen or a window. The menu opens, and you can play.

You can also type or paste (Ctrl+V) the place of the folder and press Enter.
The launcher remembers it, so you do this only once. Your files are only read,
never changed. To name another folder later: SETTINGS, GAME FILES, CHANGE.

![The launcher asks for the folder with the game files](docs/images/first-start.png)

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
| `dune2` | the launcher, with Classic and Enhanced | `make run` |
| `enhanced` | Enhanced by itself, for work on it | `make run-enhanced` |

`--help` lists the options of each. On Windows the same `src/native/CMakeLists.txt`
builds in the UCRT64 shell of MSYS2; [docs/launcher.md](docs/launcher.md)
has the details. `make package` makes the `.zip` for players, from WSL.

## Legal

The author's own work here is under the [MIT License](LICENSE). It does not cover
the original program and game, or the software of others.

Dune II and its code belong to their copyright holders. This is an unofficial
project with no connection to them. `src/dune2`, `src/dune2-v107` and what is
translated from them are a **reconstruction** of the original program.

The FM chip is emulated by [Nuked OPL3](src/native/vendor/nuked-opl3/README.md)
(LGPL 2.1 or later).
