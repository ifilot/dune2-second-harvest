"""Build and run machine_test.c, and see it fail on changed constants.

  python3 tests/native/dos/machine_check.py [--picture FILE.ppm]
"""
import argparse
import re
import resource
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
DOS = ROOT / 'src/native/dos'
SOURCES = [ROOT / 'tests/native/dos/machine_test.c', DOS / 'machine/machine.c', DOS / 'machine/host_clock.c',
           DOS / 'engine/time/clock.c', DOS / 'engine/time/vretrace.c']
# One constant of machine.c each, as a text to replace.
CHANGES = [('#define CLOCK_DIVISOR 19887u', '#define CLOCK_DIVISOR 19886u'),
           ('#define FRAME_NS 14268123u', '#define FRAME_NS 14368123u'),
           ('value & 63;', 'value & 127;'),
           ('m.start * 4u', 'm.start * 2u'),
           ('#define LATE_NS 250000000u', '#define LATE_NS 9000000000u'),
           ('host > most', 'host < 0'),
           ('if (last->move && ', 'if (last->mouse && '),
           ('extended = m.extended', 'extended = dos_bios_data[KEYBOARD_STATE] & AFTER_E0'),
           ('#define VIDEO_BYTES 0x10000u', '#define VIDEO_BYTES 0x10001u')]


def build(target, sources, *options):
    subprocess.run(['gcc', '-std=c17', '-fsigned-char', '-O1', '-g', '-Wall', '-Wextra', *options,
                    '-I', DOS / 'machine', '-o', target, *sources], check=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--picture')
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='machine_check_') as work:
        work = Path(work)
        picture = options.picture or work / 'test.ppm'
        program = work / 'test'
        build(program, SOURCES, '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover')
        status = subprocess.run([program, picture]).returncode
        build(program, SOURCES, '-Werror')
        before = resource.getrusage(resource.RUSAGE_CHILDREN)
        status |= subprocess.run([program, picture], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode
        after = resource.getrusage(resource.RUSAGE_CHILDREN)
        print('processor time of the whole test: %.0f ms' % (
            1000 * (after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime)))

        text = (DOS / 'machine/machine.c').read_text()
        for old, new in CHANGES:
            if text.count(old) != 1:
                sys.exit('not found once in machine.c: %s' % old)
            changed = work / 'machine.c'
            changed.write_text(text.replace(old, new))
            build(program, [changed if s.name == 'machine.c' else s for s in SOURCES], '-w')
            run = subprocess.run([program, picture], capture_output=True, text=True)
            lines = re.findall(r'FAILED (line \d+)', run.stdout)
            print('%s: %s  %s' % ('rejected as it must be' if lines else 'NOT REJECTED', new, ', '.join(lines[:4])))
            status |= not lines
    if status:
        print('machine_check: FAILED')
    return status


if __name__ == '__main__':
    sys.exit(main())
