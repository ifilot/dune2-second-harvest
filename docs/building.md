# What makes the bytes match

The same source gives the original program only if the tools, their options
and a few other inputs are right too. The build takes care of all of them.
This page says what they are.

## Tools

- **Tools.** Borland C++ 3.1, TASM 3.1 and TLINK 5.1, run in DOSBox. The build
  checks their SHA-256 first (`tools/toolchain.sha256`).
- **DOS names.** Sources have readable names in folders. Each module is
  compiled in a folder of its own, from copies under DOS names. In the copies,
  the names in `#include "..."` lines are replaced; nothing else changes.

## DUNE2.EXE

`make original` runs `tools/build_dune2.py` for both versions. It follows the link plan of the version,
`link/dune2-link.json` in `src/dune2` and `src/dune2-v107`. The plan gives the
link order, the place of each module (resident, overlay or library), and the
options for each file.

- **Library.** The engine modules are first put into a library, `WW.LIB`, and
  linked from there.
- **Overlays.** C files of overlays are compiled with `-Yo`.
- **Line numbers.** All C files are compiled with `-y`. It adds line numbers to
  the object files, which TLINK leaves out of the program, but it also changes
  some of the code.
- **Link date.** TLINK stores the DOS date in the program: 21 November 1992 for
  version 1.0 and 7 January 1993 for 1.07. The build sets the date inside
  DOSBox.
- **File times.** `bcc` passes the time of each source file to TASM, where it
  can change the order of public names and with it the entries of an overlay.
  All copies therefore get one fixed time. The time itself is our choice.
- **Clean memory.** The code that `bcc` makes can depend on what an earlier
  program left in memory. `CLRMEM.COM` (`tools/clrmem.asm`) clears it before
  each compilation. The build tool holds its assembled bytes, so NASM is not
  needed.
- **Version 1.07.** A file is taken from `src/dune2-v107` if it is there,
  otherwise from `src/dune2`.

Where the original source is not known, the plan fills in:

- **Empty modules.** Some code segments of the original are empty and belong to
  no known file: three in version 1.0, four in 1.07. The build generates them.
- **Stand-ins.** `game/offsets.c` and `game/tileanim.c` hold only data. Which
  original files the data came from is unknown, so they are compiled into the
  code segment of a neighbouring module.

One file, `engine/files/utility.c`, was probably compiled with Borland C++ 2.0.
It is written so that 3.1 gives the same bytes.

