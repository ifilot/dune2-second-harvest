#!/usr/bin/env python3
"""The one executable with the launcher on Windows x64, from WSL.

  python3 tests/native/dos/windows_launcher_check.py [--install DIR]

Builds src/native here and, with the UCRT64 tools of MSYS2 (DUNE2_MSYS2, else
/mnt/c/msys64), in a new folder of the Windows TEMP, which is removed at the
end. That folder gets the tracked files only, nothing of binaries/, and the
translated C from here, because MSYS2 has no pycparser. Then without window, on
the virtual clock:
  - the checks of names and layout of launcher_check.py on the Windows build;
  - classic100, classic107 and classic100 again in one run, from a folder of v1.0
    only whose name has letters outside ASCII, print the same frames and the
    same sound events as here;
  - without a folder, and with a wrong one, it says so and ends with 2;
  - a folder saves/stock100 is renamed, one beside the program is not.
  - given: no installed file has files of the game in it
    (../original_data_check.py);
  - menu: with a hidden window, on the clock of the host (--rehearse), the
    walk of launcher_check.py through every page, with both engines, the
    battle behind it and a second start. The pages are the pictures of Linux.
Nothing appears on the Windows desktop and there is no sound.

  --install DIR  keep the program there: dune2.exe, its DLLs and a README. It has
                 nothing of the game in it: the player names the folder.

Ends with 77 where there is no MSYS2 or no game."""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.append(str(Path(__file__).resolve().parents[1]))
import builds  # noqa: E402
import launcher_check as launcher  # noqa: E402
import original_data_check as original_data  # noqa: E402
import windows_check as windows  # noqa: E402
import xvfb  # noqa: E402
from adaptations_check import ROOT, check, failures  # noqa: E402

WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/windows-launcher'))
launcher.WORK = WORK
BUILD = r'''set -e
cd "$(dirname "$0")"
here=$(cygpath -m "$PWD")
cmake -S tree/src/native -B build -G Ninja -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release \
    "-DCLASSIC100_TRANSLATED=$here/translated-v100" \
    "-DCLASSIC107_TRANSLATED=$here/translated-v107"
cmake --build build --target dune2
cmake --install build --prefix program
strip program/dune2.exe
'''
README = """Dune II: Second Harvest for Windows x64. Start dune2.exe.

It needs your own copy of Dune II, version 1.0 or 1.07, in English. At the
first start, drop its folder (the one with DUNE.PAK) on the window, or paste
its place with Ctrl+V and press Enter. Nothing is written into that folder.

Saved games go to the folder saves beside dune2.exe, with a folder in it for
each version of Classic (classic100, classic107, classic107plus) and one for
Enhanced (enhanced). second-harvest.cfg remembers the place of the game and what
you chose in the menu.

Enhanced is in development. In a match F1 shows the keys, F10 opens the menu,
F5 saves and F9 loads.
F11: full screen. dune2.exe --help lists the options.
"""

def linux_menu(exe):
    here = WORK / 'menu'
    here.mkdir()
    shutil.copy(exe, here)
    (here / 'game').symlink_to(launcher.GAME)
    return launcher.check_rehearsed('Linux', here, here / 'dune2', 'game', *xvfb.ON)[1]


def compare_menus(sides):
    """The installed program on Windows, and the one built here under Xvfb."""
    for side, pictures in sides.items():
        for name, data in pictures.items():
            (WORK / ('%s-%s' % (side.lower(), name))).write_bytes(data)
    if len(sides) == 2:
        for name in launcher.PICTURES:
            one, two = (sides[side][name + '.ppm'] for side in ('Windows', 'Linux'))
            if name in ('linked', 'ready'):     # the folder in the bar is each side's own
                one, two = map(launcher.without_bar, (one, two))
            check(one == two, 'menu: %s differs from Linux' % name)
        print('menu: %d pages are the same pictures on both' % len(launcher.PICTURES))
    else:
        print('NOT RUN: the menu on Linux (no Xvfb)')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--install', type=Path)
    options = parser.parse_args()
    if not (launcher.GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % launcher.GAME)
        return 77
    if not (windows.MSYS2 / 'ucrt64/bin/gcc.exe').is_file():
        print('NOT RUN: no UCRT64 tools of MSYS2 in %s' % windows.MSYS2)
        return 77
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    exe = shutil.copy(builds.launcher() / 'dune2', WORK / 'dune2')
    engines = [word for e in ('classic100', 'classic107', 'classic100') for word in ('--engine', e)]
    stage = Path(tempfile.mkdtemp(prefix='dune2-app-', dir=windows.windows_temp()))
    folder, game = stage / 'program', 'Spiel \u00e9\u0416'

    def windows_build():
        windows.send(stage, {**{'tree/' + name: ROOT / name for name in original_data.cloned()},
                             **{'translated-' + version: builds.translated(version)
                                for version in launcher.ENGINES.values()}})
        shutil.copytree(launcher.GAME, stage / game)
        (stage / 'build.sh').write_text(windows.UNPACK + BUILD)
        built = subprocess.run([windows.MSYS2 / 'usr/bin/bash.exe', '-l', './build.sh'], cwd=stage,
                               capture_output=True, text=True, errors='replace',
                               env=dict(os.environ, MSYSTEM='UCRT64', CHERE_INVOKING='1',
                                        WSLENV='MSYSTEM:CHERE_INVOKING'))
        (WORK / 'windows-build.log').write_text(built.stdout + built.stderr)
        if built.returncode:
            sys.exit('FAIL: the Windows build\n' + (built.stdout + built.stderr)[-3000:])
        print('Windows: built; ' + ' '.join(sorted(p.name for p in folder.iterdir())))
        shutil.copytree(folder, stage / 'menu')
        # Once it is there, all that looks at it or runs it.
        return builds.together(played, windows_menu, given, refused_and_renamed)[:2]

    def start(name, *words):
        return launcher.play(folder / 'dune2.exe', stage / name, launcher.SCRIPT, '--sound-log', 'sound.log', *words)

    def played():
        return start('run', '--game', '../' + game, *engines)

    def windows_menu():
        return launcher.check_rehearsed('Windows', stage / 'menu', stage / 'menu/dune2.exe', '../' + game)[1]

    def given():
        done = subprocess.run([sys.executable, original_data.__file__, '--files', folder,
                               '--others', windows.MSYS2 / 'ucrt64/bin'], capture_output=True, text=True)
        print((done.stdout + done.stderr).rstrip())
        check(done.returncode == 0, 'given: status %d' % done.returncode)

    def refused_and_renamed():
        launcher.check_build(stage / 'build/dune2.exe', windows.MSYS2 / 'ucrt64/bin/nm.exe')
        status, _, text = start('none', '--engine', 'classic100')
        check(status == 2 and 'No game folder is linked' in text, 'without a folder: exit %d, %s' % (status, text))
        status, _, text = start('wrong', '--link', '../build', '--engine', 'classic100')
        check(status == 2 and 'not a folder of Dune II' in text, 'a wrong folder: exit %d, %s' % (status, text))
        print('without a folder and with a wrong one: refused')
        # Folders of the names before 2026-12-29; beside the program they are the first port's.
        shutil.copytree(folder, stage / 'beside')
        for place, saves, name in ((stage / 'old', '../old', 'classic100'), (stage / 'beside', '../BESIDE', 'stock100')):
            (place / 'stock100').mkdir(parents=True)
            (place / 'stock100/_SAVE000.DAT').write_bytes(b'x')
            launcher.play(stage / 'beside/dune2.exe', stage / 'renamed', 'quit\n', '--saves', saves, '--engine', 'classic100')
            there = sorted(p.parent.name for p in place.glob('*/_SAVE000.DAT'))
            check(there == [name], 'renamed: %s, not %s' % (there, name))
        print('renamed: stock100 is classic100; not beside the program')

    try:
        jobs = [windows_build, lambda: launcher.play(exe, WORK / 'run-linux', launcher.SCRIPT, '--sound-log', 'sound.log',
                                                     '--game', launcher.GAME, *engines)]
        if xvfb.there():
            jobs.append(lambda: linux_menu(exe))
        there, linux, *menu = builds.together(*jobs)
        (status, frames, text), pictures = there
        check(linux[0] == 0 and len(linux[1]) == 24, 'Linux: exit %d, %d frames' % (linux[0], len(linux[1])))
        (WORK / 'windows.txt').write_text(text)
        check(status == 0, 'Windows: exit %d\n%s' % (status, text[-1000:]))
        check(text == linux[2], 'Windows prints something else:\n%s\nLinux:\n%s' % (text, linux[2]))
        # One file for each run of an engine: it holds the last one.
        logs = [(place / 'sound.log').read_text().replace('\r', '') for place in (stage / 'run', WORK / 'run-linux')]
        check(logs[0] == logs[1] and logs[0], 'the sound logs differ')
        check(frames != linux[1][8:] + linux[1][:8], 'rejection: another order of the versions is not noticed')
        written = sorted(p.name for p in (stage / 'run/saves').iterdir())
        check(written == ['classic100', 'classic107'], 'saves: %s' % written)
        if not failures:
            print('Windows as Linux: %d frames, %d events for the sound card of the last run' % (
                len(frames), len(logs[0].splitlines())))
        compare_menus(dict(zip(('Windows', 'Linux'), [pictures] + menu)))
        if options.install and not failures:
            install = options.install.resolve()
            if install.exists() and not (install / 'dune2.exe').is_file():
                sys.exit('refusing to replace %s' % install)
            shutil.copytree(folder, install, dirs_exist_ok=True)
            (install / 'README.txt').write_text(README, newline='\r\n')
            for old in 'campaign.dat', 'libopl3.dll':       # of an older version
                (install / old).unlink(missing_ok=True)
            print('installed: %s' % install)
    finally:
        shutil.rmtree(stage, ignore_errors=True)
        if stage.exists():
            print('left behind: %s' % stage)
    if failures:
        return 1
    print('PASS: the launcher on Windows x64')
    return 0


if __name__ == '__main__':
    sys.exit(main())
