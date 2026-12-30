#!/usr/bin/env python3
"""The files of the game in memory (src/native/app/store.c) and the patch.

  python3 tests/native/store_check.py STORE_CHECKS

STORE_CHECKS is the program of store.c here. DUNE2_GAME names a folder of
v1.0, else binaries/game-v1.0; ends with 77 without one. DUNE2_GAME_V107 names
one of v1.07, else build/dune2/v107-files/game; without it two parts are left
out, and said so.
  - SHA-256 as hashlib has it, for lengths around its blocks;
  - a folder of v1.0 gives both versions, every byte of v1.0 as in the folder,
    and with a folder of v1.07 at hand every byte of that too;
  - a folder of v1.07 gives both as well, v1.0 with the archives of the v1.0
    folder, and 1.0.7+ is the same from either folder;
  - a DUNE2.EXE that was changed or is not there makes no difference;
  - refused with a reason: no folder, a folder of something else, an archive
    missing, one changed, the archives of the two versions mixed;
  - a damaged or shortened patch is refused, either one;
  - the tracked patches are what tools/dune2_store_patch.py makes of the
    folders.
Rejection: the comparison sees one changed byte of a loose file."""
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GAME = Path(os.environ.get('DUNE2_GAME', ROOT / 'binaries/game-v1.0'))
GAME107 = Path(os.environ.get('DUNE2_GAME_V107', ROOT / 'build/dune2/v107-files/game'))
PATCHES = ROOT / 'src/native/patches'
MACHINE = ('DUNE.CFG', 'DUNE2.EXE')     # the store has its own
failures = []


def check(good, text):
    if not good:
        failures.append(text)
        print('FAIL: ' + text)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def folder(path):
    return {p.name.upper(): digest(p) for p in path.iterdir()
            if p.is_file() and p.suffix.upper() != '.EXE' and p.name.upper() not in MACHINE}


def link(program, *paths):
    """({version: {name: digest}}, the lines about the folders); 'made' among
    the sets holds those that a patch or the rules made."""
    text = subprocess.run([program, 'link', *map(str, paths)], capture_output=True, text=True, check=True).stdout
    sets, said, made = {}, [], set()
    for line in text.splitlines():
        words = line.split('  ')
        if len(words) == 2 and len(words[0]) == 64:
            files[words[1]] = words[0]
        elif line.startswith('v1.'):
            files = sets[line.split(':')[0]] = {}
            if ', made' in line:
                made.add(line.split(':')[0])
        else:
            said.append(line)
    for files in sets.values():
        for name in MACHINE:
            files.pop(name, None)
    sets['made'] = made
    return sets, said


def nothing(sets):
    return not any(files for version, files in sets.items() if version != 'made')


def main():
    program = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as work:
        work = Path(work)
        for size in (0, 1, 55, 56, 63, 64, 65, 119, 120, 1000):
            (work / 'x').write_bytes(bytes(i * 7 % 256 for i in range(size)))
            got = subprocess.run([program, 'sha', work / 'x'], capture_output=True, text=True).stdout.split()[0]
            check(got == digest(work / 'x'), 'SHA-256 of %d bytes' % size)
        empty = work / 'empty'
        empty.mkdir()
        for path, reason in ((work / 'nowhere', 'There is no such folder.'), (empty, 'not a folder of Dune II')):
            sets, said = link(program, path)
            check(reason in said[0] and nothing(sets), 'accepted: %s' % said)
        if not (GAME / 'DUNE.PAK').is_file():
            print('NOT RUN: no game files in %s' % GAME)
            return 1 if failures else 77

        sets, said = link(program, GAME)
        check(said == ['linked %s' % GAME], 'v1.0: %s' % said)
        check(sets['v1.0'] == folder(GAME), 'v1.0 is not what the folder has')
        check(bool(sets.get('v1.07')) and sets['made'] == {'v1.07', 'v1.07+'}, 'v1.07 is not there, or not made')
        print('v1.0: %d files; v1.07 by the patch: %d' % (len(sets['v1.0']), len(sets['v1.07'])))
        if (GAME107 / 'DUNE.PAK').is_file():
            archives = {n: d for n, d in folder(GAME107).items() if n.endswith('.PAK')}
            made = {n: d for n, d in sets['v1.07'].items() if n.endswith('.PAK')}
            check(made == archives and len(made) == 13, 'v1.07 by the patch is not v1.07')
            alone = link(program, GAME107)[0]
            check(alone['v1.07'] == folder(GAME107), 'a folder of v1.07 alone')
            old = {n: d for n, d in folder(GAME).items() if n.endswith('.PAK')}
            back = {n: d for n, d in alone['v1.0'].items() if n.endswith('.PAK')}
            check(back == old and len(back) == 13 and alone['made'] == {'v1.0', 'v1.07+'},
                  'v1.0 by the patch is not v1.0')
            check({n: d for n, d in alone['v1.07+'].items() if n.endswith('.PAK')} ==
                  {n: d for n, d in sets['v1.07+'].items() if n.endswith('.PAK')}, '1.0.7+ is not the same')
            # A read set is not replaced by a made one.
            both = link(program, GAME, GAME107)[0]
            check(both['made'] == {'v1.07+'}, 'both folders: %s are made' % both['made'])
            for name, first, second in (('v100-v107.bin', GAME, GAME107), ('v107-v100.bin', GAME107, GAME)):
                subprocess.run([sys.executable, ROOT / 'tools/dune2_store_patch.py', 'make', first, second,
                                work / 'p'], check=True, stdout=subprocess.DEVNULL)
                check((work / 'p').read_bytes() == (PATCHES / name).read_bytes(), 'the tracked %s is another' % name)
            print('v1.07: the 13 archives as in its folder, and v1.0 from them; both patches made again: the same')
        else:
            print('NOT RUN: the comparison with v1.07 and the patch made again (no %s)' % GAME107)

        copy = work / 'copy'
        shutil.copytree(GAME, copy)
        for path in copy.iterdir():
            path.chmod(0o644)
        # A dropped file means its folder, and quotes do not matter.
        check(link(program, ' "%s" ' % (copy / 'DUNE.PAK'))[1] == ['linked %s' % copy], 'a file of the folder')
        loose = copy / 'OPTIONS.CFG'
        loose.write_bytes(b'\x00' + loose.read_bytes()[1:])
        check(link(program, copy)[0]['v1.0'] != folder(GAME), 'rejection: a changed loose file is not seen')
        for name in ('ATRE.PAK', 'SCENARIO.PAK'):
            data = bytearray((GAME / name).read_bytes())
            data[len(data) // 2] ^= 1
            (copy / name).write_bytes(data)
            sets, said = link(program, copy)
            check(name in said[0] and 'changed' in said[0] and nothing(sets),
                  'accepted a changed %s: %s' % (name, said))
            shutil.copyfile(GAME / name, copy / name)
        # Many files of the player's own do not crowd out an archive.
        crowd = [copy / ('F%04d.TXT' % i) for i in range(400)]
        for path in crowd:
            path.write_bytes(b'x')
        sets, said = link(program, copy)
        check(said == ['linked %s' % copy] and sum(n.endswith('.PAK') for n in sets['v1.0']) == 13,
              'a folder of many files: %s' % said)
        for path in crowd:
            path.unlink()
        # A refused folder leaves what was linked before.
        (copy / 'HARK.PAK').unlink()
        sets, said = link(program, GAME, copy)
        check('HARK.PAK is missing' in said[1] and sets['v1.0'], 'a missing archive: %s' % said)
        if (GAME107 / 'DUNE.PAK').is_file():
            shutil.copyfile(GAME / 'HARK.PAK', copy / 'HARK.PAK')
            shutil.copyfile(GAME107 / 'INTRO.PAK', copy / 'INTRO.PAK')
            said = link(program, copy)[1]
            check('mixed' in said[0], 'mixed versions: %s' % said)
        if (GAME107 / 'DUNE.PAK').is_file():
            later = work / 'later'
            shutil.copytree(GAME107, later)
            for path in later.iterdir():
                path.chmod(0o644)
            for name in ('DUNE.PAK', 'SCENARIO.PAK', 'ATRE.PAK'):
                data = bytearray((GAME107 / name).read_bytes())
                data[len(data) // 2] ^= 1
                (later / name).write_bytes(data)
                sets, said = link(program, later)
                check(name in said[0] and 'changed' in said[0] and nothing(sets),
                      'accepted a changed %s of v1.07: %s' % (name, said))
                shutil.copyfile(GAME107 / name, later / name)
            # One archive of v1.0 among those of v1.07.
            shutil.copyfile(GAME / 'DUNE.PAK', later / 'DUNE.PAK')
            sets, said = link(program, later)
            check('mixed' in said[0] and 'DUNE.PAK' in said[0] and nothing(sets), 'mixed versions: %s' % said)
            shutil.copyfile(GAME107 / 'DUNE.PAK', later / 'DUNE.PAK')
            # The program of the folder is not read: any or none will do.
            whole = link(program, later)[0]
            (later / 'DUNE2.EXE').write_bytes(b'not a program')
            check(link(program, later)[0] == whole, 'DUNE2.EXE changes what is linked')
            (later / 'DUNE2.EXE').unlink()
            check(link(program, later)[0] == whole, 'without DUNE2.EXE')
        for start in (GAME, GAME107):
            if not (start / 'DUNE.PAK').is_file():
                continue
            done = subprocess.run([program, 'damage', start], capture_output=True, text=True)
            check(done.returncode == 0, 'the damaged patch from %s: %s' % (start, done.stdout))
            print(done.stdout.splitlines()[-1])
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
