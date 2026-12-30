#!/usr/bin/env python3
"""The port on Windows x64, from WSL: build, play, compare with Linux.

  python3 tests/native/dos/windows_check.py [--install DIR] [--window]

Translates the game, builds it here and with the UCRT64 tools of MSYS2
(DUNE2_MSYS2, else /mnt/c/msys64) in a new folder of the Windows TEMP, which
is removed at the end. The Windows program gets the translated C, so Python is
not needed there. The script of program_check.py is played on
both without window and on the virtual clock. The checksums of the frames, the
messages and the sound log have to be the same. The program is started from
WSL directly, without the PATH of MSYS2: its DLLs have to be beside it.

  --install DIR  keep the program, its DLLs and a README there
  --window       then show the game on the Windows desktop for some 20 seconds,
                 on the clock of the host and with sound, to the title with the
                 main menu; that picture is kept beside the logs

Ends with 77 where there is no MSYS2 or no game."""
import argparse
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
import program_check as program  # noqa: E402

ROOT, WORK, check = program.ROOT, program.WORK, program.check
MSYS2 = Path(os.environ.get('DUNE2_MSYS2', '/mnt/c/msys64'))
# Files of the tree that the build reads, besides the translated C.
SOURCES = ('src/native', 'src/dune2/include', 'tests/native/dos/host_demo.c')
BUILD = r'''set -e
cd "$(dirname "$0")"
here=$(cygpath -m "$PWD")
cmake -S tree/src/native/dos -B build -G Ninja \
    "-DDUNE2_TRANSLATED=$here/translated" "-DDUNE2_LOWER_INCLUDE=$here/include"
cmake --build build --target dune2
mkdir -p program
strip -o program/dune2.exe build/dune2.exe
ldd build/dune2.exe | awk '$3 ~ /^\/ucrt64\// {print $3}' | while read -r dll; do cp "$dll" program/; done
'''
README = """Dune II v1.0 for Windows x64. Start it in a console with the folder of the game (DUNE.PAK, DUNE2.EXE and the rest):
  dune2.exe --saves C:\\path\\to\\saves C:\\path\\to\\DUNE2
Nothing is written into the folder of the game; F11 is full screen, dune2.exe --help lists the options.
"""
WINDOW = 'wait 12\nkey Escape\nwait 6\nframe title.ppm\nwait 1\nquit\n'


UNPACK = 'set -e\ncd "$(dirname "$0")"\ntar xf all.tar\nrm all.tar\n'


def send(stage, given):
    """{name in the folder on the Windows drive: file or folder here}, as one
    archive that UNPACK opens there: file by file it takes longer than the
    build."""
    with tarfile.open(stage / 'all.tar', 'w') as out:
        for name, path in given.items():
            out.add(path, name)


def windows_temp():
    name = subprocess.run(['/mnt/c/Windows/System32/cmd.exe', '/c', 'echo %TEMP%'], cwd='/mnt/c',
                          capture_output=True, text=True, check=True).stdout.strip()
    return Path(subprocess.run(['wslpath', name], capture_output=True, text=True, check=True).stdout.strip())


def play(exe, place, script, *options, timeout=900):
    """Returns (status, what it printed, the sound log)."""
    place.mkdir()
    (place / 'script.txt').write_text(script)
    done = subprocess.run([exe, *options, '--script', 'script.txt', '--saves', 'saves', '--sound-log', 'sound.log',
                           '../game'], cwd=place, capture_output=True, text=True, timeout=timeout)
    log = place / 'sound.log'
    return (done.returncode, (done.stdout + done.stderr).replace('\r', ''),
            log.read_text().replace('\r', '') if log.is_file() else '')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--install', type=Path)
    parser.add_argument('--window', action='store_true')
    options = parser.parse_args()
    if not (program.GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % program.GAME)
        return 77
    if not (MSYS2 / 'ucrt64/bin/gcc.exe').is_file():
        print('NOT RUN: no UCRT64 tools of MSYS2 in %s' % MSYS2)
        return 77
    tree = program.adaptations.prepare(program.adaptations.translator())
    program.adaptations.check_translation(tree, program.adaptations.config())
    exe = program.build(tree, 'plain', 'OFF')

    here = WORK / 'windows'
    shutil.rmtree(here, ignore_errors=True)
    here.mkdir(parents=True)
    shutil.copytree(program.GAME, here / 'game')
    linux = play(exe, here / 'linux', program.SCRIPT, '--headless', '--virtual-clock')
    check(linux[0] == 0, 'Linux: exit %d' % linux[0])

    stage = Path(tempfile.mkdtemp(prefix='dune2-port-', dir=windows_temp()))
    try:
        send(stage, {**{'tree/' + name: ROOT / name for name in SOURCES}, 'translated': tree / 'build/port/v100',
                     'include': tree / 'src/native/dos/include', 'game': program.GAME})
        (stage / 'build.sh').write_text(UNPACK + BUILD)
        built = subprocess.run([MSYS2 / 'usr/bin/bash.exe', '-l', './build.sh'], cwd=stage, capture_output=True,
                               text=True, errors='replace',
                               env=dict(os.environ, MSYSTEM='UCRT64', CHERE_INVOKING='1',
                                        WSLENV='MSYSTEM:CHERE_INVOKING'))
        (here / 'build.log').write_text(built.stdout + built.stderr)
        if built.returncode:
            sys.exit('FAIL: the Windows build\n' + (built.stdout + built.stderr)[-3000:])
        folder = stage / 'program'
        print('Windows: built; ' + ' '.join(sorted(p.name for p in folder.iterdir())))
        windows = play(folder / 'dune2.exe', stage / 'run', program.SCRIPT, '--headless', '--virtual-clock')
        (here / 'windows.txt').write_text(windows[1])
        (here / 'windows-sound.log').write_text(windows[2])
        check(windows[0] == 0, 'Windows: exit %d\n%s' % (windows[0], windows[1][-800:]))
        frames = [line for line in linux[1].splitlines() if line.startswith('frame ')]
        check(len(frames) == 7, 'Linux drew %d frames' % len(frames))
        check(windows[1] == linux[1], 'Windows prints something else:\n%s\nLinux:\n%s' % (windows[1], linux[1]))
        check(windows[2] == linux[2] and linux[2], 'the sound logs differ')
        # The comparison must see one pixel: the frames of another moment.
        check(windows[1] != linux[1].replace(frames[3], frames[4]), 'another frame is not noticed')
        if not program.failures:
            print('Windows as Linux: %d frames and %d events for the sound card' % (
                len(frames), len(linux[2].splitlines())))
        if options.window and not program.failures:
            status, text, log = play(folder / 'dune2.exe', stage / 'window', WINDOW, timeout=120)
            check(status == 0 and 'frame ' in text, 'window: exit %d\n%s' % (status, text[-800:]))
            if (stage / 'window/title.ppm').is_file():
                shutil.copy(stage / 'window/title.ppm', here)
            print('window: exit %d; %s; %d events for the sound card' % (
                status, ' '.join(l for l in text.splitlines() if l.startswith('frame ')), len(log.splitlines())))
        if options.install and not program.failures:
            install = options.install.resolve()
            if install.exists() and not (install / 'dune2.exe').is_file():
                sys.exit('refusing to replace %s' % install)
            shutil.rmtree(install, ignore_errors=True)
            shutil.copytree(folder, install)
            (install / 'README.txt').write_text(README.replace('\n', '\r\n'), newline='')
            print('installed: %s' % install)
    finally:
        shutil.rmtree(stage, ignore_errors=True)
        if stage.exists():
            print('left behind: %s' % stage)
    if program.failures:
        return 1
    print('PASS: the port on Windows x64')
    return 0


if __name__ == '__main__':
    sys.exit(main())
