#!/usr/bin/env python3
"""The launcher with its two engines under AddressSanitizer and UBSan.

  python3 tests/native/dos/launcher_sanitized_check.py

Builds src/native with both in reporting mode and runs
  - the walk of launcher_check.py through the menu under Xvfb: every page,
    classic100, classic107 twice and 1.0.7+, the battle behind it, a second start;
  - without a window, with the script of program_check.py, classic100 twice in
    one process and classic107 and classic100 in another: classic100 must
    draw after itself and after the other version what it draws first.
All three side by side.
Reports allowed are those that program_check.py knows of the game itself, and
unaligned access. Ends with 77 without the game."""
import os
import re
import shutil
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import builds  # noqa: E402
import launcher_check as launcher  # noqa: E402
import program_check as program  # noqa: E402
import xvfb  # noqa: E402
from adaptations_check import ROOT, check, failures  # noqa: E402

WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/launcher-sanitized'))
launcher.WORK = WORK
SAN = '-fsanitize=address,undefined -fsanitize-recover=address -fno-omit-frame-pointer'
ENV = dict(ASAN_OPTIONS='halt_on_error=0:detect_leaks=0', ALSOFT_DRIVERS='null')


def reports(what, text):
    found = {(Path(file).name, function) for file, function in
             re.findall(r'^SUMMARY: AddressSanitizer: \S+ (\S+?):\d+\S* in (\w+)', text, re.M)}
    # The engines' names have their prefix here.
    found = {(file, re.sub(r'^classic10[07]_', '', function)) for file, function in found}
    check(found <= program.KNOWN, '%s, AddressSanitizer: %s' % (what, sorted(found - program.KNOWN)))
    other = sorted({line for line in re.findall(r'.*runtime error.*', text) if 'misaligned address' not in line})
    check(not other, '%s, UBSan: %s' % (what, other[:10]))
    print('%s: %d known places of the game, no others' % (what, len(found)))


def main():
    if not (launcher.GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % launcher.GAME)
        return 77
    WORK.mkdir(parents=True, exist_ok=True)
    exe = shutil.copy(builds.launcher('launcher-sanitized', '-DCMAKE_C_FLAGS=' + SAN) / 'dune2', WORK / 'dune2')
    os.environ.update(ENV)

    def menu():
        place = WORK / 'menu'
        shutil.rmtree(place, ignore_errors=True)
        place.mkdir()
        shutil.copy(exe, place)
        (place / 'game').symlink_to(launcher.GAME)
        text = launcher.check_rehearsed('sanitized', place, place / 'dune2', 'game', *xvfb.ON)[0]
        (WORK / 'menu.txt').write_text(text)
        reports('menu', text)

    def engines(*names):
        what = ' and then '.join(names)
        status, frames, text = launcher.play(exe, WORK / ('run-' + names[0]), launcher.SCRIPT, '--game', launcher.GAME,
                                             *[word for name in names for word in ('--engine', name)], timeout=5400)
        check(status == 0 and len(frames) == 16, '%s: exit %d, %d frames\n%s' % (what, status, len(frames), text[-1500:]))
        reports(what, text)
        return frames[:8], frames[8:]

    jobs = [lambda: engines('classic100', 'classic100'), lambda: engines('classic107', 'classic100')]
    if xvfb.there():
        jobs.append(menu)
    else:
        print('NOT RUN: the menu (no Xvfb)')
    (first, again), (other, after) = builds.together(*jobs)[:2]
    check(first == again, 'classic100 after itself draws something else')
    check(first == after, 'classic100 after classic107 draws something else than alone')
    check(first != other, 'rejection: the two versions draw the same')
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
