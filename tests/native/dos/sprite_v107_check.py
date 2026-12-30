#!/usr/bin/env python3
"""sprite.c with -DDUNE2_V107 against sprite.asm of DUNE2.EXE v1.07 under the
emulator: the cases of sprite_check.py, the frames from the SHP files of v1.07.

  PYTHONPATH=... python3 tests/native/dos/sprite_v107_check.py [--draws N]

Needs make original (else status 77).
"""
import shutil
import struct
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'tools'))
import dune2_port_emu_v107 as v107  # noqa: E402
import sprite_check as base  # noqa: E402

base.Machine = v107.Machine
base.GAME = base.ROOT / 'build/dune2/v107-files/game'
base.DEFINES = ['DUNE2_V107']
# [2708:0050..0067] in v1.07.
base.CODE_VARIABLES = {name: off + 4 for name, off in base.CODE_VARIABLES.items()}


def frame_offsets(data):
    """v1.07: two words per frame, an offset from the word behind the count
    and a number for the segment (0 in every file), and two words more for the
    end of the file."""
    count = struct.unpack_from('<H', data)[0]
    offsets = struct.unpack_from('<%dI' % (count + 1), data, 2)
    if offsets[count] + 2 != len(data):
        return None
    return [o + 2 if o else 0 for o in offsets[:count]]


def selected(data, at, ax, dx):
    """The original returns the pointer normalized."""
    assert dx == 0 or ax < 16, (ax, dx)
    return data.address(16 * (dx - base.DATA) + ax) if dx else None


def noise_table(rng):
    """Entries whose segment number stays small and whose sum does not pass
    64 KiB, so that the pointer is one the host can follow."""
    table = bytearray(base.noise(rng, 64, 0.3))
    for at in range(2, 62, 4):
        table[at + 1] &= 0x7f
        table[at + 2:at + 4] = struct.pack('<H', rng.choice((0, 0, 1, 3)))
    return bytes(table)


base.frame_offsets, base.selected, base.noise_table = frame_offsets, selected, noise_table


# Each change of v1.07 put back to v1.0 by itself; the draws must notice.
UNDONE = (('the priority page read with 7 bits', '#define PRIORITY_MASK       0x07', '#define PRIORITY_MASK       0x7f'),
          ('a skip of 0 pixels reads', '    if (*cx == 0)\n        return 0;\n#endif', '#endif'),
          ('a negative DX paints', ' && !(d->dx & 0x8000)) {', ') {'),
          ('a clear run behind the window counted from its edge',
           'product = (uint32_t)(uint16_t)(0 - cx + d->skip_left) * d->scale_x;\n'
           '    on_screen = (uint16_t)((product >> 8) - d->skip_screen);',
           'product = (uint32_t)(uint16_t)(0 - cx) * d->scale_x + d->x_fraction;\n'
           '    on_screen = (uint16_t)(product >> 8);'))


def undone(name, old, new):
    with tempfile.TemporaryDirectory() as folder:
        native = Path(folder) / 'dos'
        shutil.copytree(base.ROOT / 'src/native/dos', native)
        source = native / 'engine/video/sprite.c'
        text = source.read_text()
        assert text.count(old) == 1, name
        source.write_text(text.replace(old, new))
        base.VIDEO, saved = source.parent, base.VIDEO
        try:
            base.run_draws(base.Sprites(), 3000, 1)
        except base.Difference:
            print('rejection: %s is rejected' % name)
        else:
            raise SystemExit('rejection check failed: %s passed' % name)
        finally:
            base.VIDEO = saved


def main():
    if v107.missing():
        print('NOT RUN: no %s' % ', '.join(v107.missing()))
        return 77
    base.main()
    for case in UNDONE:
        undone(*case)
    # The difference between the versions must be seen: the v1.0 module
    # against the v1.07 program.
    base.DEFINES = []
    try:
        base.run_draws(base.Sprites(), 2000, 1)
    except base.Difference as error:
        print('rejection: the module of v1.0 is rejected (%s...)' % str(error)[:60])
        return 0
    raise SystemExit('rejection check failed: the module of v1.0 passed')


if __name__ == '__main__':
    sys.exit(main())
