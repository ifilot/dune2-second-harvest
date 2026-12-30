#!/usr/bin/env python3
"""The battle behind the menu on Windows x64, from WSL, without a window.

  python3 tests/native/dos/windows_backdrop_check.py [--seconds N]

Takes the target backdrop_checks from builds.py here and builds it with the
UCRT64 tools of MSYS2, as windows_launcher_check.py does. The source crosses to
the Windows drive as one archive: file by file that takes longer than the build.
Then, both sides beside each other:
  - without the clock the first two battles have the pictures of Linux;
  - classic100 and classic107 after a battle that was stopped while it loaded
    and while it was fought draw what they draw without one;
  - with the clock, for N seconds (5), it measures how many pictures come
    and how much of a processor they take, on both sides, beside a menu that
    asks 60 times a second and beside one that is hidden (backdrop_check.py,
    judge: too slow counts only when the machine had time for it);
  - the buffers for the pictures do not lie in the file of the program.
Nothing appears on the desktop and there is no sound. Ends with 77 where there
is no MSYS2 or no game."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.append(str(Path(__file__).resolve().parents[1]))
import backdrop_check as backdrop  # noqa: E402
import builds  # noqa: E402
import launcher_check as launcher  # noqa: E402
import original_data_check as original_data  # noqa: E402
import windows_check as windows  # noqa: E402
import windows_launcher_check as windows_launcher  # noqa: E402
from adaptations_check import ROOT, check, failures  # noqa: E402

WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/windows-backdrop'))
BUILD = windows.UNPACK + windows_launcher.BUILD.split('cmake --build')[0].replace('-DBUILD_TESTING=OFF', '-DBUILD_TESTING=OFF -DBACKDROP_CHECKS=ON') + r'''cmake --build build --target backdrop_checks
mkdir program
cp build/backdrop_checks.exe program
for dll in glfw3 glew32 libopenal-1 libgcc_s_seh-1 libstdc++-6 libwinpthread-1; do cp /ucrt64/bin/$dll.dll program; done
'''
PICTURES = 'fast start take 3000 stop'
SESSION = 'play classic100 play classic107'
LARGEST = 3 << 20 # bytes: 3 MB of pictures belong into memory, not into the file
BATTLES = 'start sleep 150 stop start take 60 stop ' + SESSION


def pack(stage, translated):
    """The tracked files as they are now, the test, the translated C and the game."""
    windows.send(stage, {**{'tree/' + name: ROOT / name for name in
                            original_data.cloned('src', 'tools', 'tests/native/dos/backdrop_test.c')},
                         **{'translated-' + version: folder for version, folder in translated.items()},
                         'game': launcher.GAME})


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--seconds', type=int, default=5)
    seconds = parser.parse_args().seconds
    if not (launcher.GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % launcher.GAME)
        return 77
    if not (windows.MSYS2 / 'ucrt64/bin/gcc.exe').is_file():
        print('NOT RUN: no UCRT64 tools of MSYS2 in %s' % windows.MSYS2)
        return 77
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    backdrop.WORK = WORK
    exe, = backdrop.programs('backdrop_checks')
    translated = {version: builds.translated(version) for version in launcher.ENGINES.values()}
    stage = Path(tempfile.mkdtemp(prefix='dune2-back-', dir=windows.windows_temp()))
    try:
        pack(stage, translated)
        (stage / 'build.sh').write_text(BUILD)
        built = subprocess.run([windows.MSYS2 / 'usr/bin/bash.exe', '-l', './build.sh'], cwd=stage,
                               capture_output=True, text=True, errors='replace',
                               env=dict(os.environ, MSYSTEM='UCRT64', CHERE_INVOKING='1',
                                        WSLENV='MSYSTEM:CHERE_INVOKING:CMAKE_BUILD_PARALLEL_LEVEL'))
        (WORK / 'windows-build.log').write_text(built.stdout + built.stderr)
        if built.returncode:
            sys.exit('FAIL: the Windows build\n' + (built.stdout + built.stderr)[-3000:])

        def there(name, commands):
            """(status, lines, errors) on Windows"""
            place = stage / name
            place.mkdir()
            (place / 'script.txt').write_text(backdrop.SCRIPT)
            words = ['--', '--headless', '--virtual-clock', '--script', 'script.txt'] if 'play' in commands else []
            done = subprocess.run([stage / 'program/backdrop_checks.exe', '../game', *commands.split(), *words],
                                  cwd=place, capture_output=True, text=True, errors='replace', timeout=1800)
            return done.returncode, done.stdout.replace('\r', '').splitlines(), done.stderr.replace('\r', '')

        def frames(lines):
            return [line for line in lines if re.match('frame|played', line)]

        one, two, alone, after = builds.together(
            lambda: backdrop.play(exe, 'pictures', PICTURES), lambda: there('pictures', PICTURES),
            lambda: there('alone', SESSION), lambda: there('after', BATTLES))
        check(one[0] == two[0] == 0 and one[1] == two[1] and len(one[1]) == 3002,
              'pictures: exit %d and %d, %d lines here and %d there\n%s' % (
                  one[0], two[0], len(one[1]), len(two[1]), two[2][-1000:]))
        print('Windows as Linux: 3000 pictures of the battles 1 to %d' % max(b for b, _ in backdrop.pictures(two[1])))
        check(alone[0] == after[0] == 0 and frames(alone[1]) == frames(after[1]) and len(frames(alone[1])) == 16,
              'after a battle: exit %d and %d\n%s' % (alone[0], after[0], after[2][-1000:]))
        print('after two battles: %d frames as without; %s' % (
            sum(line.startswith('frame') for line in after[1]), ', '.join(re.findall('stopped in .*', after[2]))))
        # The clock last, with nothing but these two running.
        tries = iter(range(9))
        judged = builds.together(
            lambda: backdrop.judge(lambda commands: backdrop.play(exe, 'cost', commands)[:3], 'Linux', seconds),
            lambda: backdrop.judge(lambda commands: there('cost-%d' % next(tries), commands), 'Windows', seconds))
        for side, verdict in zip(('Linux', 'Windows'), judged):
            check(verdict is not False, 'the battle is too slow on %s' % side)
        size = (stage / 'program/backdrop_checks.exe').stat().st_size
        check(size < LARGEST, 'the program has %d bytes: are the pictures in the file?' % size)
        print('Windows: the program with the test has %d bytes' % size)
    finally:
        shutil.rmtree(stage, ignore_errors=True)
        if stage.exists():
            print('left behind: %s' % stage)
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
