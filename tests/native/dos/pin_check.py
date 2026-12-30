#!/usr/bin/env python3
"""Plays recordings of DOS with the port tied to them (pin_replay.py): the
port gets each interrupt after the same call as DOS did.

  python3 tests/native/dos/pin_check.py [--version v107] [--at-once N] [session ...]

The recordings are made by dos_probe.py --log and lie in build/dune2/dos-q
(v1.0) and build/dune2/dos-q107 (v1.07), or in the folder that
DUNE2_PIN_REFERENCES names (with /107 behind it for v1.07). Without them, the
game or the translator the check is not run (status 77). Without a session
named, all of both versions are played: about a minute when the sessions have
passed before, some minutes when the places have to be searched (pin_replay.py;
it begins with the places of the run before, and DUNE2_PIN_WAYS=no searches anew).

A session passes when
  - every call of a counted function is the one that DOS made at that place,
    and at every interrupt the two random generators, the pointer and the
    times at which something is due next are those of DOS (late, lost,
    other, unlike are 0);
  - every checkpoint is equal in all 64000 pixels to what the port had on the
    screen near that record, or each pixel is that of one of two pictures of
    the port that follow each other: the emulator showed it half drawn;
  - the files that the program wrote are equal, saved games but for two words
    that hold an address of the memory of DOS (saved in pin_replay.py).
A checkpoint at which the program has ended shows DOS and is not compared.

Rejection, on the beginning of one session: another start value of the random
generator, another function in one call, a changed pixel and a changed byte of
a saved game are found.
"""
import argparse
import json
import os
import shutil
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
import slots  # noqa: E402
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SESSIONS = ROOT/'tests/dune2/play_session'
FOLDER = {'v100': 'dos-q', 'v107': 'dos-q107'}
BEGIN = 1000            # records of the rejection cases
WRONG = 'late', 'lost', 'other', 'unlike'


def references(version):
    named = os.environ.get('DUNE2_PIN_REFERENCES')
    if named:
        return Path(named)/'107' if version == 'v107' else Path(named)
    return ROOT/'build/dune2'/FOLDER[version]


def wrong(result):
    """What is not as it was in DOS."""
    found = []
    for run, counts in enumerate(result['runs'], 1):
        if not counts:
            found.append('run %d did not end' % run)
        elif any(counts[k] for k in WRONG):
            found.append('run %d: %s' % (run, ', '.join('%s %d' % (k, counts[k]) for k in WRONG)))
    for name, row in result['screens'].items():
        if name not in result['ended'] and row['pixels'] != 0 and row.get('half') != 0:
            found.append('%s: %s pixels' % (name, row['pixels']))
    for name, places in result['files'].items():
        if places:
            found.append('%s: %s' % (name, ' '.join(places[:8])))
    return found


def beginning(change=None):
    """Of a recording only the first records."""
    def cut(out):
        lines, kept = (out/'list1.txt').read_text().splitlines(), []
        for line in lines:
            if line[0] in 'TKM' and sum(k[0] in 'TKM' for k in kept[-2*BEGIN:]) >= BEGIN:
                break
            kept.append(line)
        if change:
            kept = change(out, kept)
        (out/'list1.txt').write_text('\n'.join(kept+['E'])+'\n')
    return cut


def other_start(out, lines):
    return ['S %#x' % (int(line.split()[1], 0) ^ 1) if line[0] == 'S' else line for line in lines]


def other_call(out, lines):
    """The function of one call in the middle becomes another one."""
    ignored = {int(line.split()[1]) for line in lines if line[0] == 'I'}
    numbers = [int(line.split()[2]) for line in lines if line[0] == 'F']
    data = bytearray((out/'calls1.bin').read_bytes())
    last = [int(line.split()[1+sum(k[0] == 'V' for k in lines)+1]) for line in lines if line[0] == 'T'][-1]
    at = next(k for k in range(3*last//4, last) if struct.unpack_from('<H', data, 2*k)[0] & 0x3ff not in ignored)
    old = struct.unpack_from('<H', data, 2*at)[0]
    new = next(n for n in numbers if n != old & 0x3ff)
    struct.pack_into('<H', data, 2*at, old & ~0x3ff | new)
    (out/'calls1.bin').write_bytes(data)
    return lines


def rejection(replay, program, name, reference, out):
    """The cases that must be found, and the same without a change, which
    must not; a line for each that is not as it has to be."""
    from PIL import Image
    def counts(change, folder):
        return replay.play(program, SESSIONS/(name+'.json'), reference, out/folder, change=beginning(change))['runs'][0]
    failed = []
    plain = counts(None, 'plain')
    if not plain or any(plain[k] for k in WRONG):
        failed.append('the beginning without a change: %s' % plain)
    seen = counts(other_start, 'start')
    if not seen or not seen['unlike']:
        failed.append('another start value was not found: %s' % seen)
    seen = counts(other_call, 'call')
    if not seen or not seen['other']:
        failed.append('another call was not found: %s' % seen)

    # A picture and a saved game of our own.
    pictures = out/'pictures'
    shutil.rmtree(pictures, ignore_errors=True)
    (pictures/'port/frames').mkdir(parents=True)
    (pictures/'dos/frames').mkdir(parents=True)
    image = Image.new('RGB', (640, 400))
    image.crop((0, 0, 320, 200)).save(pictures/'port/frames/one.0.ppm')
    image.putpixel((319, 199), (4, 0, 0))
    image.save(pictures/'dos/frames/one.png')
    row = replay.screens(pictures/'dos', pictures/'port', {'one': {}}, {})['one']
    if row['pixels'] != 1 or not wrong(dict(runs=[], ended=[], files={}, screens=dict(one=row))):
        failed.append('a changed pixel was not found: %s' % row)
    chunks = [('UNIT', 0, 128)]
    a = bytearray(128)
    struct.pack_into('<I', a, 0x12, 0xfffffffe)
    b = bytearray(a)
    struct.pack_into('<I', b, 0x12, 0x7ffffffe)
    if replay.saved(chunks, a, chunks, b):
        failed.append('the word of an idle script counts')
    for place in 0x11, 0x12, 0x16:
        c = bytearray(b)
        c[place] ^= 1
        if not replay.saved(chunks, a, chunks, c):
            failed.append('a changed byte at %#x of a saved unit was not found' % place)
    return failed


def session(version, name, reference, out):
    """One session in a program of its own (pin_replay.py): threads of this one
    would take turns at the work that is done here in Python."""
    done = subprocess.run([sys.executable, str(HERE/'pin_replay.py'), '--version', version, '--session', name,
                           str(reference), str(out)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if done.returncode:
        raise RuntimeError('%s %s: pin_replay.py ended with %d\n%s' % (version, name, done.returncode, done.stderr[-2000:]))
    return json.loads((out/'result.json').read_text())


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--version', choices=list(FOLDER))
    parser.add_argument('--at-once', type=int, default=slots.AT_ONCE)
    parser.add_argument('--keep', action='store_true', help='use the programs that were built before')
    parser.add_argument('names', nargs='*', metavar='session')
    args = parser.parse_args()
    work = {}
    for version in [args.version] if args.version else FOLDER:
        folder = references(version)
        found = sorted(p.parent.parent.name for p in folder.glob('*/reference/log.json'))
        names = [n for n in args.names if n in found] if args.names else found
        if names:
            work[version] = names
    named = {n for names in work.values() for n in names}
    missing = [n for n in args.names if n not in named]
    if not work or missing:
        print('NOT RUN: no recording with a log%s in %s' % (
            ' of '+', '.join(missing) if missing else '', ', '.join(str(references(v)) for v in FOLDER)))
        return 77
    os.environ.setdefault('DUNE2_PIN_BUILD', str(Path(os.environ.get('DUNE2_PORT_BUILD', ROOT/'build/dune2'))/'pin-check'))
    sys.path.insert(0, str(HERE))
    import pin_replay as replay
    programs = {}
    for version in work:
        programs[version] = replay.Program(version)
        if not args.keep:
            replay.build(version)
        if not (programs[version].game/'DUNE.PAK').is_file():
            print('NOT RUN: no game files in %s' % programs[version].game)
            return 77
    for program in programs.values():   # once, for all sessions
        replay.addresses(program.port), replay.reads_port(program.port), replay.reads_dos(program)
    failed = 0
    with ThreadPoolExecutor(args.at_once) as pool:
        jobs = {}
        version = next(iter(work))
        name = 'session' if 'session' in work[version] else work[version][0]
        cases = pool.submit(slots.placed, rejection, replay, programs[version], name, references(version)/name/'reference',
                            replay.WORK/'rejection')
        for version, names in work.items():
            for name in names:
                jobs[version, name] = pool.submit(slots.placed, session, version, name, references(version)/name/'reference',
                                                  replay.WORK/version/name)
        for line in cases.result():
            failed += 1
            print('FAIL rejection: '+line)
        for (version, name), job in jobs.items():
            result = job.result()
            found = wrong(result)
            screens = {n: row for n, row in result['screens'].items() if n not in result['ended']}
            half = [n for n, row in screens.items() if row['pixels']]
            failed += bool(found)
            print('%s %s %s: %d calls, %d screens equal%s, %d files' % (
                'FAIL' if found else 'pass', version, name, sum(c['calls'] for c in result['runs'] if c),
                len(screens), ' (half drawn: %s)' % ', '.join(half) if half and not found else '',
                len(result['files'])), flush=True)
            for line in found:
                print('  '+line)
    print('%d sessions, %d failed' % (len(jobs), failed))
    return bool(failed)


if __name__ == '__main__':
    raise SystemExit(main())
