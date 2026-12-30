#!/usr/bin/env python3
"""replace/game/savegame.c and loadgame.c, built with DUNE2_V107, against the
routines of DUNE2.EXE v1.07.

The cases of savegame_check.py, run on the overlays of v1.07 (stub segments
3275 and 32BC) under dune2_port_emu_v107.Machine; the random records now also
have numbers outside their pools and scripts that stand still. The host's C
without DUNE2_V107 must be rejected.

  python3 tests/native/dos/savegame_v107_check.py [save file ...]

Status 77 when make original has not run.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import dune2_port_emu_v107 as v107  # noqa: E402
import savegame_check as check  # noqa: E402


def main():
    missing = v107.missing()
    if missing:
        print('NOT RUN: no %s' % ', '.join(missing))
        return 77
    check.EXE = v107.VERSION.read()
    check.Machine = v107.Machine
    check.LOAD_STUB, check.SAVE_STUB = 0x3275, 0x32bc
    check.LOAD_OFFSETS = {'units': 0x3aa, 'structures': 0x43c, 'teams': 0x4da}
    check.SAVE_OFFSETS = {'units': 0x394, 'structures': 0x41c, 'teams': 0x4a1}
    check.DEFINES = ['-DDUNE2_V107']
    check.V107 = True
    status = check.main()

    # the v1.0 routines must not pass for those of v1.07
    import tempfile
    check.DEFINES = []
    check.OUTSIDE = False               # v1.0 would write outside its pools
    with tempfile.TemporaryDirectory() as directory:
        library = check.build(directory, 'v100.so')
        rejected = []
        for part in (check.check_random, check.check_stopped):
            try:
                part(library)
            except check.Differs:
                rejected.append(part.__name__[6:])
    print('rejection: the v1.0 routines rejected by %s' % (', '.join(rejected) or 'NOTHING'))
    return 1 if status or len(rejected) != 2 else 0


if __name__ == '__main__':
    sys.exit(main())
