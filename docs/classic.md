# Classic

Classic is the original program, not a rewrite: the recovered C source of
DUNE2.EXE, translated by a tool to C for a 64-bit system. Only what surrounded
the game in 1992 is written by hand: DOS, the hardware, Borland's library and
the assembly modules.

| Part | What it does |
|---|---|
| `src/dune2`, `src/dune2-v107` | the source of versions 1.0 and 1.07; the second folder holds only the files that differ |
| `tools/dune2_port_lower.py` (with `_front`, `_types`, `_emit`) | the translator |
| `src/native/dos/adaptations.json` | every change to the text of the game, with its reason and proof |
| `src/native/dos/replace` | functions of the C source that hold inline assembly |
| `src/native/dos/engine`, `game`, `scenes`, `ui`, `sound` | C in place of the assembly modules and the drivers |
| `src/native/dos/machine` | clock, timer, VGA, keyboard and mouse |
| `src/native/dos/rtl` | Borland's library and the file services of DOS |
| `src/native/dos/host` | window, scripts, options, and the start and end of a run |

The build of the launcher does all of it. One version as a program of its own,
for tests:

    python3 tools/dune2_port_lower.py --all            # writes build/port/v100
    cmake -S src/native/dos -B build/dos -G Ninja -DDUNE2_TRANSLATED=$PWD/build/port/v100
    cmake --build build/dos --target dune2
    build/dos/dune2 --saves FOLDER FOLDER_OF_THE_GAME

For version 1.07 give the translator `--version v107 --config
src/native/dos/adaptations-v107.json`, and cmake `-DDUNE2_V107=ON`.

## The translator

It keeps the arithmetic of Borland C++ 3.1 for the 8086:

- `int` has 16 bits, `long` 32, `char` is signed, records are packed. The result
  of every operation is cut to its size: `60 * 600` is -29536.
- Constants, shifts and divisions follow Borland, also where C leaves the result
  open. Two operands of 8 bits are combined and compared in 8 bits.
- Arguments are evaluated from right to left. For operators Borland's order
  depends on how heavy the operands are; the translator has a model of it. For
  70 places where the order matters it was read from the compiled game; they are
  the `order_sites` of `adaptations.json`.
- A far pointer becomes a pointer of the host. Where the source needs a segment
  or an offset it calls `dos_fp_seg`, `dos_fp_off` and `dos_mk_fp`.
- A variable that an interrupt changed in DOS (`service_reads`) is read through
  `host_service()`, which lets the time go by.
- Inline assembly and access to ports are refused with an error. Such functions
  are listed under `omit` and stand in `replace`.

The output needs these flags of GCC. MSVC was not tried.

| Flag | Why |
|---|---|
| `-fsigned-char` | plain `char` is signed |
| `-fno-strict-aliasing` | the game reads one object through pointers of other types |
| `-fno-aggressive-loop-optimizations` | loops run past the end of arrays into what lies behind |
| `-fno-delete-null-pointer-checks` | in DOS address 0 can be read; the test may come afterwards |
| `-fwrapv-pointer` | pointers are computed outside their object |

`tests/native/lower` compares the translator with output of Borland's compiler:
3878 lines from 49 programs. `order_check.py` compares Borland's listing of each
file with the original program and the table of orders with the listing.

## Adaptations

An adaptation replaces a range of lines before the translation. It holds the
SHA-256 of the original lines, so it stops the build when the source changes.
The first letters of its name say where it came from, not what it does.

`adaptations-v107.json` is made from `adaptations.json` by
`tests/native/dos/adaptations_v107.py`; do not edit it by hand. Version 1.07 has
other neighbours in memory, so an entry that writes down a neighbour's value may
need another value there (`neighbours_check.py`).

Most adaptations are for one kind of fault: the original reads outside a table
or through a null pointer, and DOS had something harmless there. On a modern
system the program would stop or read something else. The replacement gives what
DOS read, and its check runs the original's code to show that.
`original-defects-notes.txt` lists such faults.

Changes that a player can switch are H1 (the questions about the manual) and,
in 1.07 only, H2 and H3 ([classic107plus.md](classic107plus.md)). Without their
options the game is the original.

## The machine

**Memory.** Conventional memory is one array, `dos_memory`, with Borland's far
heap inside, so that sizes, order of blocks and free memory are close to DOS.
The program stands at segment 0800h. Extended memory is a pool with the
headers and the first fit of the original (`xms.c`), about 15 MB.

**Time.** The clock of the game runs at 60 Hz. With music the timer runs at 72 Hz,
and the clock takes five of every six interrupts, as in DOS. The picture is taken at each retrace, 70.086 Hz.
A program for DOS also depends on the speed of the processor: the main loop runs
as often as it can, draws a random number in each pass and scrolls the map by a
tile in each pass while a button is held. So passes and drawing have a price in
cycles (`cost.h`), measured in DOSBox at 20000 cycles; `--cycles` changes the
speed. Reading files and the code of menus cost nothing.

**Interrupts** happen only when the game calls `host_service()`. The drawing of
the window is done by the thread of the game; slow drawing slows the game.

**Outside the map.** The original reads and writes tiles outside its map of 4096
tiles. In DOS the units lie behind the map and other data in front of it.
Here the map has a room of its own (`dos_map_room` in `services.c`):

- The number in front of the map (tile -1) is the same as in DOS.
- The row below the map (tiles 4096 to 4159) is units 0 and 1 in DOS.
  `row64_sync` keeps it equal to them, once in each pass.
- Everything else reads as zero. In DOS an explosion there, of a Death Hand at
  the edge, damages the records of units 2 and up. That is not reproduced.
- Tile -n and tile 16384 - n are one place in DOS and two here. No script shows a
  difference.

`tests/native/lower/bounds_play.py` plays all scripts with every index checked
and fails for a place that is not in its table.

**Sound.** The music driver ALFX.DRV is run from the player's file
([launcher.md](launcher.md)); the driver for speech and samples is written in C
(`sbdig.c`). `output.c` mixes both, `device.c` plays them through OpenAL. Music
sequences with an impossible channel, three each in two of the files, are not started; in
DOS the driver writes over its own data.

**Saved games** have the format of DOS and can be exchanged with it. Version 1.07
refuses those of 1.0, as it did.

## Checks

    python3 tests/native/dos/run_all.py              every check, about 15 minutes
    python3 tests/native/dos/run_all.py --quick      the regression kind, a minute or two
    python3 tests/native/dos/run_all.py --changed    only those whose inputs changed
    python3 tests/native/dos/run_all.py NAME ...     single ones

Each check also plants faults that it has to find. One that lacks something, such
as the recordings, ends with 77 and counts as not run. Do not start `run_all.py`
twice at once: it already uses every processor.

| Kind of proof | Where |
|---|---|
| Routine against routine: the machine code of DUNE2.EXE under an emulator and the C of the port get the same input. The assembly modules, 408 rows of translated functions, loading and saving | `function_diff_check.py`, `graphics_check.py`, `sprite_check.py`, `save_chunks_check.py` and others |
| The library against Borland's | `tests/native/rtl`, `*_inline_check.py` |
| The program against recordings of the DOS game: 219 checkpoints of 8 sessions | `dos_compare_check.py` |
| The program with every interrupt at the place where DOS had it. It then makes the same calls, draws the same random numbers and shows the same pictures | `pin_check.py` |
| Sound against recordings of DOSBox, speed of scrolling | `sound_dos_check.py`, `scroll_check.py` |
| 114 scripts through menus, missions, saves and campaigns, against stored sums of picture, colours and state of the game | `play_check.py` |
| Sanitizers, Windows, the launcher | `launcher_sanitized_check.py`, `windows_check.py` and others |

**The regression kind does not compare with the original.** It shows that nothing
has changed since the last time that was done. After a change of the translator
or of `adaptations.json`, and before a push, run everything.

**When the sums of `play_check.py` differ.** Anything that costs machine time moves
animations and random numbers, and with them the sums. The check then says
"shifted" when each frame still shows the same scene; `--renew` writes the new
sums, on a tree on which the other checks have passed. "CHANGED" or status 3
means that something else happens in the game: look at it first. `--record` takes
whatever the game shows, so never use it as an answer to a failure.

**Recordings.** `dos_compare_check.py --record` and `dos_probe.py --log` make them
with DOSBox. The sessions they play are in `tests/dune2/play_session`;
`tools/dune2_play_session.py` plays them in the DOS program and
`host_session.py` in Classic. On a busy machine DOSBox falls behind;
record when nothing else runs.

## What is not proven

- 155 of the 759 functions have no comparison of their own with the original. Some
  were tried and gave no answer; `function_diff_table.py` names them.
- On screens that chance decides (idle units, the mentat's face), pictures are
  compared only with the interrupts of DOS. The program by itself is compared
  within the range in which two runs of DOS differ.
- The speed was measured against DOSBox at 20000 cycles, not against a computer
  of 1992. DOSBox plays FM music about 6 dB louder than Classic does.
- The survey of places that depend on a neighbour in memory rests on reading and on
  the scripts. More may exist.
- In one recorded session the harvester left a second time before the end in 3 of
  11 runs of DOS and in 2 of 51 here. That can be chance; it was not looked into
  (`harvest_count.py`).
- Few people have played it for long. Expect faults.
