#!/usr/bin/env python3
"""wsaframe.c with -DDUNE2_V107 against wsaframe.asm of DUNE2.EXE v1.07: the
cases of wsaframe_check.py.

  python3 tests/native/dos/wsaframe_v107_check.py

Needs make original (else status 77).
"""
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'tools'))
import dune2_port_emu_v107 as v107  # noqa: E402
import wsaframe_check as base  # noqa: E402

base.Machine = v107.Machine


def main():
    if v107.missing():
        print('NOT RUN: no %s' % ', '.join(v107.missing()))
        return 77
    frames = base.pictures()
    modes, edge, drawn = base.check(base.load('wsaframe_v107', ['DUNE2_V107']), frames)
    print('wsa_frame_placement v1.07: %d cases equal (mode 0: %d, 1: %d, 2: %d, 3: %d), %d of the defect '
          'and height 0; %d calls changed the page' % (sum(modes), *modes, edge, drawn))
    try:
        base.check(base.load('wsaframe_v100'), frames, quick=True)
    except AssertionError:
        print('rejection: the module of v1.0, which reads all 8 bits of the priority page, is rejected')
    else:
        sys.exit('rejection check FAILED: the module of v1.0 was accepted')
    return 0


if __name__ == '__main__':
    sys.exit(main())
