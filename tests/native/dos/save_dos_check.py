#!/usr/bin/env python3
"""Saved games written by the running port, loaded by the DOS program in DOSBox.

  PORT_LOWER=<folder of the translator> python3 tests/native/dos/save_dos_check.py

The port plays the first mission by script and saves (at the start; after an
order to move a trike; with the yard building a slab). DOSBox loads each file
from its title menu and saves again; the port does the same with its own file,
and the two second files are compared (not the first one: the game runs for
some seconds before the second save, and a unit may die in them):
  - the same units, buildings and teams by number, with the same type and owner.
The game runs for some seconds between DOS's load and its save, so clocks,
delays, moving units and uncovered tiles differ; those are not judged here
(save_chunks_check.py and save_program_check.py are exact). The screenshots
of both programs are left in the work folder to be looked at.
Rejection: a re-save with one unit given to another house does not pass.
Needs DOSBox, Xvfb, xdotool and Pillow; without them: NOT RUN.
"""
import shutil
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import save_translation  # noqa: E402
from save_translation import CMAKE_OPTIONS, GAME, ROOT, VERSION, run, translate  # noqa: E402
from savegame_check import chunks  # noqa: E402

sys.path.insert(0, str(ROOT / 'tools'))
RECORDS = {b'UNIT': 128, b'BLDG': 88, b'TEAM': 83}

# from the title to the first mission of House Atreides
START = ('wait 12\nkey Escape\nwait 6\nclick 140 155\nwait 15\nclick 60 90\nwait 15\nkey Escape\n'
         'wait 15\nclick 183 180\nwait 20\nkey Escape\nwait 10\nclick 160 180\nwait 20\n'
         'key Escape\nwait 30\nclick 200 180\nwait 25\n')
# options, "Save this game", the empty slot, a description
SAVE = ('frame screen.ppm\nkey F2\nwait 5\nclick 160 95\nwait 5\nclick 160 82\nwait 3\n'
        'type first\nwait 2\nkey Return\nwait 3\nquit\n')
CASES = {'start': '',
         'move': 'click 100 75\nwait 2\nclick 282 92\nwait 2\nclick 60 70\nwait 2\n',
         'build': 'click 128 120\nwait 3\nclick 282 116\nwait 60\nclick 282 116\nwait 40\n'}
RESAVE = ('wait 12\nkey Escape\nwait 6\nclick 137 171\nwait 5\nclick 160 82\nwait 6\n' + SAVE)
# title, "Load a game", the first slot; then as SAVE, DOS keys one by one
DOS_LOAD = [['wait', 5], ['key', 'Escape'], ['wait', 3], ['click', 137, 171], ['wait', 4],
            ['click', 160, 82], ['wait', 6]]
DOS_SAVE = [['key', 'F2'], ['wait', 2], ['click', 160, 95], ['wait', 2], ['click', 160, 82],
            ['wait', 2], ['key', 'a'], ['wait', .5], ['key', 'g'], ['wait', 2], ['key', 'Return'],
            ['wait', 4]]


def port_save(program, game, name, work):
    place = work / ('port-' + name)
    shutil.rmtree(place, ignore_errors=True)
    place.mkdir(parents=True)
    (place / 'script.txt').write_text(START + CASES[name] + SAVE)
    run(program, '--headless', '--virtual-clock', '--script', 'script.txt', '--saves', 'saves', game,
        cwd=place, timeout=600)
    return (place / 'saves/_SAVE000.DAT').read_bytes()


def port_resave(program, game, name, work):
    """The port loads its own save from the title menu and saves again, as
    DOS does below; the empty slot is the first line."""
    place = work / ('port-' + name)
    (place / 'again.txt').write_text(RESAVE)
    run(program, '--headless', '--virtual-clock', '--script', 'again.txt', '--saves', 'saves', game,
        cwd=place, timeout=600)
    again = place / 'saves/_SAVE001.DAT'
    return again.read_bytes() if again.is_file() else None


def dos_resave(name, save, work):
    import dune2_play_session as session
    import dune2_version
    version = dune2_version.get(VERSION)
    out = work / ('dos-' + name)
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir()
    dos = session.Session(version.reference_path(), GAME, out, shutil.which('dosbox'),
                          '/usr/lib/x86_64-linux-gnu', files={'_SAVE000.DAT': save},
                          clock='1992-12-01 12:00:00', version=version)
    dos.passes = None
    try:
        dos.start()
        for action in DOS_LOAD:
            dos.act(action)
        dos.grab().crop((0, 0, 320, 200)).save(out / 'screen.png')
        for action in DOS_SAVE:
            dos.act(action)
    finally:
        dos.stop()
    again = dos.game / '_SAVE001.DAT'      # the empty slot is the first line
    return again.read_bytes() if again.is_file() else None


def differences(saved, again):
    a, b = chunks(saved), chunks(again)
    out = []
    for tag, size in RECORDS.items():
        x, y = a.get(tag, b''), b.get(tag, b'')
        old = {x[i:i + 2]: (x[i + 2], x[i + 8]) for i in range(0, len(x), size)}
        new = {y[i:i + 2]: (y[i + 2], y[i + 8]) for i in range(0, len(y), size)}
        if tag == b'TEAM':
            old, new = dict.fromkeys(old), dict.fromkeys(new)
        if old != new:
            out.append('%s: %d and %d records' % (tag.decode(), len(old), len(new)))
    return out


def main():
    needed = [name for name in ('dosbox', 'Xvfb', 'xdotool') if not shutil.which(name)]
    if needed or not (GAME / 'DUNE.PAK').is_file() or not (GAME / 'DUNE2.EXE').is_file():
        print('NOT RUN: %s' % (', '.join(needed) or 'no game files in %s' % GAME))
        return 77
    tree = translate()
    work = save_translation.WORK / 'dos'
    host = ROOT / 'src/native/dos'
    run('cmake', '-S', host, '-B', work / 'b', '-G', 'Ninja',
        '-DDUNE2_TRANSLATED=%s' % (tree / 'build/port/v100'),
        '-DDUNE2_LOWER_INCLUDE=%s' % (tree / 'src/native/dos/include'), *CMAKE_OPTIONS)
    run('cmake', '--build', work / 'b', '--target', 'dune2')
    shutil.rmtree(work / 'game', ignore_errors=True)
    shutil.copytree(GAME, work / 'game')
    failed, files = False, {}
    for name in CASES:
        save = port_save(work / 'b/dune2', work / 'game', name, work)
        ours = port_resave(work / 'b/dune2', work / 'game', name, work)
        again = dos_resave(name, save, work)
        files[name] = save, again
        if again is None or ours is None:
            wrong = ['%s did not save' % ('DOS' if again is None else 'the port')]
        else:
            wrong = differences(ours, again)
        failed |= bool(wrong)
        print('%s: %s' % (name, 'FAILED: ' + ', '.join(wrong) if wrong else
                          'DOS loads the port\'s %d bytes and saves %d; same units and buildings as the port'
                          % (len(save), len(again))))
    save, again = files['start']
    if again:
        changed = bytearray(again)
        changed[again.index(b'UNIT') + 8 + 8] ^= 1      # the owner of the first unit
        rejected = bool(differences(again, bytes(changed)))
        failed |= not rejected
        print('rejection: a re-save with another owner of one unit %s'
              % ('does not pass' if rejected else 'PASSES'))
    failed |= files['build'][0] == files['start'][0]    # the yard did not build
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
