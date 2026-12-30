#!/usr/bin/env python3
"""Does a program bring files of the game?

  python3 tests/native/original_data_check.py [--files FOLDER_OR_FILE...]
                                                [--others FOLDER]

Without --files it builds the program of src/native as it is given away
(cmake --install) from a copy of the tracked files without binaries/ and
without build/, and looks at every file of that. This is also the proof that
nothing of the game takes part in the build.

--others names the folder of the libraries of other people. A file that is
the same there, byte for byte, is not searched: 16 bytes of an English
sentence or of a table can be the same by chance in the 6 MB of them.

What is searched: every file of the game folder of v1.0 and, when it is there,
of v1.07 (build/dune2/v107-files/game or DUNE2_GAME_V107), every member of the
archives, and what the members unpack to: pictures, sounds, texts and, as
32-bit numbers too, scripts. Each is cut into pieces of 16 bytes, and every
place of the program is compared with all of them: a stretch of 31 bytes is
always found. Pieces of at most three values, or of numbers in a row, say nothing and are
left out.
Allowed are
  - the two patches between v1.0 and v1.07 (src/native/patches/v100-v107.bin
    and v107-v100.bin), each in one piece; a stretch of the game anywhere else
    is an error;
  - what DUNE2.EXE and SETUP.EXE have too, though an archive also has it: that
    is the recovered source itself. It is counted, not judged. So are its words
    in another order;
  - ALLOWED below, each with its reason.
Rejected must be: a program with one picture linked in, and one with a member
of an archive behind it.
Ends with 77 without the game."""
import argparse
import multiprocessing
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from collections import Counter
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / 'tools'), str(Path(__file__).parent)]
sys.path.insert(1, str(ROOT / 'tests/native/dos'))
import slots  # noqa: E402
import with_game  # noqa: E402

GAME107 = Path(os.environ.get('DUNE2_GAME_V107', ROOT / 'build/dune2/v107-files/game'))
PATCHES = [ROOT / 'src/native/patches' / name for name in ('v100-v107.bin', 'v107-v100.bin')]
SIZE = 16
WORDS = struct.Struct('<%dH' % (SIZE // 2)).unpack
# Not data of the game, though its files have the same bytes.
ALLOWED = {
    b'Creative Voice File\x1a\0': 'the beginning of every VOC file, looked for by assets/decode.c',
    b'Creative Labs Sound Blaster(TM) Digital Sound': 'the name of the driver in src/native/dos/sound/sbdig.c',
    b'Concrete 2x2\0Palace\0Light Factory\0Heavy Factory\0Hi-Tech\0IX\0'
    b'WOR\0Construction Yard\0Windtrap\0Barracks\0Starport\0Refinery\0'
    b'Repair Facility\0Wall\0Turret\0Rocket Turret\0Silo\0Outpost\0':
        'the names of the buildings in src/native/enhanced/rules.c, in the order of their numbers, as in DUNE.ENG',
}
PROGRAMS = ('DUNE2.EXE', 'SETUP.EXE')


def members(data):
    """The files in an archive."""
    entries, at = [], 0
    while int.from_bytes(data[at:at + 4], 'little'):
        end = data.index(0, at + 4)
        entries.append((int.from_bytes(data[at:at + 4], 'little'), data[at + 4:end].decode('ascii')))
        at = end + 1
    bounds = [offset for offset, _ in entries] + [len(data)]
    return {name: data[offset:bounds[i + 1]] for i, (offset, name) in enumerate(entries)}


def references(game, work):
    """{label: bytes} of everything that may not be found."""
    import dune2_native_assets as assets
    import dune2_native_campaign as campaign
    found = {}
    for version, folder in (('v1.0', game), ('v1.07', GAME107)):
        if not folder.is_dir():
            print('without the files of %s' % version)
            continue
        for path in sorted(folder.iterdir()):
            data = path.read_bytes()
            if path.suffix.upper() != '.PAK':
                found['%s %s' % (version, path.name.upper())] = data
                continue
            for name, member in members(data).items():
                label = '%s %s:%s' % (version, path.name.upper(), name)
                found[label] = member
                if name.endswith('.EMC'):
                    for order in 'big', 'little':
                        found['%s as numbers, %s' % (label, order)] = b''.join(
                            int.from_bytes(member[i:i + 2], order).to_bytes(4, 'little')
                            for i in range(0, len(member) - 1, 2))
                if name.endswith('.ENG') and not name.startswith('MENTAT'):
                    found[label + ' unpacked'] = unpacked(member)
    here = Path.cwd()
    os.chdir(work)
    try:
        campaign.generate(game)
        found['the pictures and sounds of campaign.dat'] = Path('campaign.dat').read_bytes()
        for name, data in assets.extract(game):
            if not isinstance(data, int):
                found['the table ' + name] = bytes(data)
    finally:
        os.chdir(here)
    return found


def unpacked(table):
    """Every string of a text table, unpacked."""
    from dune2_text_table import FIRST, SECOND
    out = bytearray()
    for byte in table[int.from_bytes(table[:2], 'little'):]:
        if byte & 128:
            out += bytes((FIRST[byte >> 3 & 15], SECOND[byte & 127]))
        else:
            out.append(byte)
    return bytes(out)


def telling(piece):
    """Not a plain area, and not only numbers in a row."""
    if len(set(piece)) <= 3:
        return False
    words = WORDS(piece)
    step = words[1] - words[0]
    return any(b - a != step for a, b in zip(words[1:], words[2:]))


def pieces(found):
    known, nothing = {}, set()
    for label, data in found.items():
        for i in range(0, len(data) - SIZE + 1, SIZE):
            piece = data[i:i + SIZE]
            if piece in known or piece in nothing:      # most are in both versions
                continue
            if telling(piece):
                known[piece] = label
            else:
                nothing.add(piece)
    return known


def names(stretch, programs):
    """Words of the programs, only in the order of a text file: compilers put
    equal words of a program in one place."""
    return (all(byte == 0 or 32 <= byte < 127 for byte in stretch)
            and all(any(word in program for program in programs['bytes']) for word in stretch.split(b'\0')))


TABLES = {}         # known and programs, for the processes that judge


def judge(path, quiet=False):
    """The number of stretches that may not be in this file, and what there is to say."""
    known, programs = TABLES['known'], TABLES['programs']
    data = path.read_bytes()
    # (first, end) of each patch in the file
    patches = [(at, at + len(patch)) for patch in (p.read_bytes() for p in PATCHES)
               if (at := data.find(patch)) >= 0]
    own, bad = 0, []
    for i in range(len(data) - SIZE + 1):
        piece = data[i:i + SIZE]
        label = known.get(piece)
        if not label or any(at <= i <= end - SIZE for at, end in patches) or any(piece in text for text in ALLOWED):
            continue
        if piece in programs['places']:
            own += 1
        elif bad and i <= bad[-1][0] + bad[-1][1]:
            bad[-1][1] = i + SIZE - bad[-1][0]
        else:
            bad.append([i, SIZE, label])
    bad = [run for run in bad if not names(data[run[0]:run[0] + run[1]], programs)]
    said = []
    if not quiet:
        said.append('%s: %d bytes; patches %s; %d places as in the programs of the game; %d stretches of its files' % (
            path.name, len(data), ' and '.join('at %x' % at for at, _ in patches) or 'not there', own, len(bad)))
        for place, length, label in bad[:40]:
            said.append('   %7x  %4d  %s  %s' % (place, length, label, data[place:place + 24].hex(' ')))
        if len(bad) > 40:
            said.append('   and ' + ', '.join('%d of %s' % (n, k) for k, n in Counter(r[2] for r in bad).most_common(20)))
    return len(bad), said


def cloned(*folders):
    """The names of the tracked files that are there now, without the folder of the originals."""
    names = subprocess.run(['git', 'ls-files', '-z', *(folders or ('src', 'tools', 'CMakeLists.txt'))], cwd=ROOT,
                           capture_output=True, check=True).stdout.decode().split('\0')
    return [name for name in names if name and (ROOT / name).is_file()]


def clone(to):
    for name in cloned():
        (to / name).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / name, to / name)


def build(work):
    clone(work / 'tree')
    for words in (['cmake', '-S', work / 'tree/src/native', '-B', work / 'build', '-G', 'Ninja',
                   '-DBUILD_TESTING=OFF', '-DCMAKE_BUILD_TYPE=Release'],
                  ['cmake', '--build', work / 'build'],
                  ['cmake', '--install', work / 'build', '--prefix', work / 'program']):
        done = subprocess.run(words, capture_output=True, text=True,
                              env={k: v for k, v in os.environ.items() if not k.startswith(('DUNE2', 'PORT_'))})
        if done.returncode:
            sys.exit('FAIL: a clone without the game does not build\n' + (done.stdout + done.stderr)[-3000:])
    return work / 'program'


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--files', nargs='+', type=Path)
    parser.add_argument('--others', type=Path)
    options = parser.parse_args()
    game = with_game.folder()
    if not game:
        return 77
    failures = 0
    with tempfile.TemporaryDirectory(prefix='dune2-given-') as folder:
        work = Path(folder)
        given = options.files or [build(work)]
        files = sorted(p for g in given for p in (g.rglob('*') if g.is_dir() else [g]) if p.is_file())
        if not options.files:
            print('built without the game: ' + ' '.join(p.name for p in files))
        others = [p for p in files if options.others and (options.others / p.name).is_file()
                  and (options.others / p.name).read_bytes() == p.read_bytes()]
        if others:
            print('as in %s: %s' % (options.others, ' '.join(p.name for p in others)))
            files = [p for p in files if p not in others]
        found = references(game, work)
        known = pieces(found)
        # Every place of the programs, not only each sixteenth.
        texts = [data for label, data in found.items() if label.split()[-1] in PROGRAMS]
        programs = {'bytes': texts, 'places': {data[i:i + SIZE] for data in texts for i in range(len(data) - SIZE + 1)}}
        print('%d files, members and what they unpack to, %d pieces' % (len(found), len(known)))
        # Rejections, with the largest file.
        program = max(files, key=lambda p: p.stat().st_size)
        data, changed = program.read_bytes(), {}
        for what, extra in (('a picture', found['the table title']),
                            ('a sound', members((game / 'VOC.PAK').read_bytes())['BUTTON.VOC']),
                            ('31 bytes of a scenario', found['v1.0 SCENARIO.PAK:SCENA001.INI'][105:136])):
            changed[what] = work / ('changed-%d' % len(changed))
            changed[what].write_bytes(data[:len(data) // 2] + extra + data[len(data) // 2:])
        # Every file from its first byte to its last, several at a time; the
        # processes are forks and have the tables.
        TABLES.update(known=known, programs=programs)
        slots.own()             # the same for all of them
        with ProcessPoolExecutor(6, multiprocessing.get_context('fork')) as pool:
            judged = [pool.submit(slots.placed, judge, path) for path in files]
            faults = {what: pool.submit(slots.placed, judge, path, True) for what, path in changed.items()}
        for path, job in zip(files, judged):
            number, said = job.result()
            print('\n'.join(said))
            failures += number > 0
            failures += path.name in ('campaign.dat', 'assets.c') or path.suffix.upper() == '.PAK'
        base = judged[files.index(program)].result()[0]
        for what, job in faults.items():
            if job.result()[0] <= base:
                print('FAIL: %s in the program is not found' % what)
                failures += 1
        print('rejections: a picture, a sound and 31 bytes of a scenario in %s' % program.name)
    print('%d failures' % failures)
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
