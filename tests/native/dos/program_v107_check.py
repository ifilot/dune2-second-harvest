#!/usr/bin/env python3
"""The program of v1.07: translate, link with the library of v1.07, and start it.

  PORT_LOWER=<folder of the translator> python3 tests/native/dos/program_v107_check.py

program_check.py for v1.07: the tree of v107_tree.py with
adaptations-v107.json, cmake -DDUNE2_V107=ON and the game folder that
make original makes (status 77 without it). The
script is that of program_check.py with a frame of the title menu, which shows
"V1.07", in front. The frames are not compared with the original's.
Rejection: linked with the library of v1.0, whose sprite module takes the
offsets of a shape file as words, the program does not end with status 0.
"""
import os
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import program_check as program  # noqa: E402
import v107_tree  # noqa: E402
from adaptations_check import ROOT, check, failures  # noqa: E402

GAME = ROOT / 'build/dune2/v107-files/game'
program.WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/program-v107'))
program.adaptations.WORK = program.WORK / 'translation'


def main():
    if not (GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s (make original)' % GAME)
        return 77
    source = program.adaptations.translator()
    tree = v107_tree.prepare(source)
    status, totals, text = v107_tree.translate(tree, v107_tree.CONFIG)
    check(status == 0 and not totals.get('errors') and not totals.get('compile_failed'),
          'translation: status %d %s\n%s' % (status, totals, text[-2000:]))
    if failures:
        return 1
    program.GAME = GAME
    program.OPTIONS = ['-DDUNE2_V107=ON']
    program.SCRIPT = program.SCRIPT.replace('wait 12\nkey Escape\nwait 6\n',
                                            'wait 12\nkey Escape\nwait 6\nframe 0.ppm\n')
    program.both(tree, 8)

    program.OPTIONS = ['-DDUNE2_V107=OFF']
    status = program.play(program.build(tree, 'library-v100', 'OFF'), 'rejection')[0]
    check(status != 0, 'rejection: with the library of v1.0 the program still ends with 0')
    print('rejection: with the library of v1.0 exit %d' % status)
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
