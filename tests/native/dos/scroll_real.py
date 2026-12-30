#!/usr/bin/env python3
"""How fast the map scrolls in the port with the real clock.

  python3 tests/native/dos/scroll_real.py [--windows]

Not a check: the figures depend on the machine and on what else it does. Plays
scroll_small and scroll_large_units of scroll_check.py, first on the virtual
clock, then the same input again with the clock of the host: without a window,
in a window of an X server that nobody sees (xvfb-run), and with --windows
on Windows x64 (built as windows_check.py does it) without a window and in one
that is never shown (WINDOW_TEST, window.c). Always without sound. Two speeds are given, tiles by the clock of the machine and by
that of the host, and the passes of the main loop in a second of the host.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
import scroll_check as scroll  # noqa: E402

NAMES = 'scroll_small', 'scroll_large_units'


def figures(path):
    """Tiles, passes and both times over the stretches of one direction."""
    rows = [list(map(int, line.split())) for line in Path(path).read_text().splitlines()]
    rows = [row for row in rows if len(row) >= 10]
    found, last = [], None
    for row in rows:
        if last and row[6] != last[6]:
            across, down = (row[6] & 63)-(last[6] & 63), (row[6] >> 6)-(last[6] >> 6)
            if bool(across) != bool(down):
                way = (across > 0)-(across < 0), (down > 0)-(down < 0)
                if not found or found[-1][0] != way or row[0]-found[-1][2][0] > scroll.PAUSE:
                    found.append([way, row, row, 0])
                else:
                    found[-1][3] += abs(across+down)
                    found[-1][2] = row
        last = row
    found = [f for f in found if f[3] >= 4]
    tiles = sum(f[3] for f in found)
    def over(column):
        return max(1, sum(f[2][column]-f[1][column] for f in found))
    return tiles, 1000*tiles/over(0), 1000*tiles/over(9), 1000*over(7)/over(9)


def real(command, script, place, session, game):
    """Play a script of host_session.py again on the clock of the host."""
    import dune2_play_session as tool
    shutil.rmtree(place, ignore_errors=True)
    (place/'saves').mkdir(parents=True)
    path = scroll.SESSIONS/(session+'.json')
    loaded, _ = tool.load_script(path)
    for name, data in tool.extra_files(path, loaded).items():
        (place/'saves'/name).write_bytes(data)
    text = re.sub(r'^samples .*$', 'samples samples.txt', script.read_text(), flags=re.M)
    (place/'script.txt').write_text(text+'quit\n')
    # Not into a window of the user's desktop: with Wayland, GLFW would take that.
    quiet = {k: v for k, v in os.environ.items() if k not in ('WAYLAND_DISPLAY', 'DISPLAY')}
    done = subprocess.run([*command, '--mute', '--script', 'script.txt', '--saves', 'saves', '--clock', loaded['clock'],
                           game], cwd=place, env=quiet, capture_output=True, text=True, timeout=900)
    if not (place/'samples.txt').is_file() or done.returncode:
        print('  status %d: %s' % (done.returncode, (done.stdout+done.stderr)[-300:]))
    drawn = re.search(r'window: (.*)', done.stdout+done.stderr)
    return *figures(place/'samples.txt'), '; '+drawn[1].strip() if drawn else ''


def windows(program, tree, exe):
    import windows_check as other
    stage = Path(tempfile.mkdtemp(prefix='dune2-port-', dir=other.windows_temp()))
    for name in other.SOURCES:
        to = stage/'tree'/name
        to.parent.mkdir(parents=True, exist_ok=True)
        (shutil.copytree if (scroll.ROOT/name).is_dir() else shutil.copy)(scroll.ROOT/name, to)
    shutil.copytree(tree/'build/port/v100', stage/'translated')
    shutil.copytree(tree/'src/native/dos/include', stage/'include')
    shutil.copytree(program.GAME, stage/'game')
    (stage/'build.sh').write_text(other.BUILD.replace('-G Ninja', '-G Ninja -DCMAKE_C_FLAGS=-DWINDOW_TEST'))
    built = subprocess.run([other.MSYS2/'usr/bin/bash.exe', '-l', './build.sh'], cwd=stage, capture_output=True,
                           text=True, errors='replace', env=dict(os.environ, MSYSTEM='UCRT64', CHERE_INVOKING='1',
                                                                 WSLENV='MSYSTEM:CHERE_INVOKING'))
    if built.returncode:
        shutil.rmtree(stage, ignore_errors=True)
        sys.exit('the Windows build\n'+(built.stdout+built.stderr)[-3000:])
    return stage


def main():
    out = Path(os.environ.get('DUNE2_PORT_BUILD', scroll.ROOT/'build/dune2/scroll-real'))
    os.environ['DUNE2_PORT_BUILD'] = str(out)
    import program_check as program
    tree = program.adaptations.prepare(program.adaptations.translator())
    program.adaptations.check_translation(tree, program.adaptations.config())
    plain = program.build(tree, 'plain', 'OFF')
    program.OPTIONS = [o for o in program.OPTIONS if o != '-DWINDOW=OFF']+['-DWINDOW=ON', '-DCMAKE_C_FLAGS=-DWINDOW_TEST']
    window = program.build(tree, 'window', 'OFF')
    ways = [('Linux', [plain, '--headless'], out/'linux', program.GAME),
            ('Linux, window', ['xvfb-run', '-a', '-s', '-screen 0 1300x900x24', window], out/'linux-window', program.GAME)]
    stage = None
    if '--windows' in sys.argv[1:]:
        stage = windows(program, tree, plain)
        ways.append(('Windows', [stage/'program/dune2.exe', '--headless'], stage/'run', '../../game'))
        ways.append(('Windows, window', [stage/'program/dune2.exe'], stage/'run-window', '../../game'))
    try:
        for name in NAMES:
            status, found, last = scroll.play(plain, name, out/'virtual')
            print('%-20s virtual clock %6.1f tiles a second%s' % (name, scroll.speed(found), '; '+last if status else ''))
            for label, command, place, game in ways:
                tiles, machine, host, passes, drawn = real(command, out/'virtual'/name/'run1.script', place/name, name, game)
                print('  %-16s %6.1f by the machine, %6.1f by the host; %d tiles, %d passes a second%s' % (
                    label, machine, host, tiles, passes, drawn), flush=True)
    finally:
        if stage:
            shutil.rmtree(stage, ignore_errors=True)


if __name__ == '__main__':
    main()
