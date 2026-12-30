#!/usr/bin/env python3
"""Plays the sessions of tests/dune2/play_session with the port and compares
them with recordings of the original program.

  python3 tests/native/dos/dos_compare_check.py [session ...]
  python3 tests/native/dos/dos_compare_check.py --record [session ...]

--record makes the recordings: the original under DOSBox, through
dos_probe.py, into build/dune2/dos-compare/NAME/reference; seven minutes when
the machine is idle. DUNE2_DOS_REFERENCES names another folder of the same
form. Without recordings, the game or the translator the check is not run
(status 77).

For every session listed in dos_compare.json (each is one of the files of
tests/dune2/play_session):
  - all checkpoints pass by their regions, and the files that the program
    wrote are compared, as tools/dune2_play_session.py does it;
  - the checkpoints of the list are still screens, on which three recordings
    of DOS agree in every pixel. There all 64000 pixels of the port, with
    the pointer where DOS had it, have to be equal within WATCH seconds
    (some have an animation in them, the recorder waited for one picture);
  - the other checkpoints differ between two runs of the original as well.
    For them the smallest number of different pixels is printed, no more.
Rejection: a reference with one pixel changed is not equal.
"""
import json
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
import slots  # noqa: E402
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
GAME = ROOT/'binaries/game-v1.0'
SESSIONS = ROOT/'tests/dune2/play_session'
REFERENCES = Path(os.environ.get('DUNE2_DOS_REFERENCES', ROOT/'build/dune2/dos-compare'))
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT/'build/dune2/dos-compare-check'))
WATCH = 15
AT_ONCE = int(os.environ.get('DUNE2_JOBS', slots.AT_ONCE))
STILL = json.loads((HERE/'dos_compare.json').read_text())


def record(name):
    out = ROOT/'build/dune2/dos-compare'/name
    out.parent.mkdir(parents=True, exist_ok=True)
    done = subprocess.run([sys.executable, str(HERE/'dos_probe.py'), '--session', str(SESSIONS/(name+'.json')),
                           '--out-dir', str(out)], capture_output=True, text=True)
    print('%-10s %s' % (name, ((done.stdout or done.stderr).strip().splitlines() or ['no output'])[-1]), flush=True)
    return done.returncode


def play(program, name, reference, out, still, until=None):
    done = subprocess.run([sys.executable, str(HERE/'host_session.py'), '--program', str(program),
                           '--session', str(SESSIONS/(name+'.json')), '--reference', str(reference),
                           '--out-dir', str(out), '--exact', str(WATCH), '--still', ','.join(still) or '-',
                           *(['--until', until] if until else [])],
                          capture_output=True, text=True)
    exact = out/'exact.json'
    rows = json.loads(exact.read_text()) if exact.is_file() else {}
    last = ((done.stdout+done.stderr).strip().splitlines() or ['no output'])[-1]
    stopped = [line for line in done.stdout.splitlines() if line.startswith('FAIL ')]
    return done.returncode, rows, last, stopped


def rejection(program, folder):
    """session.json up to the second screen, against a changed reference."""
    from PIL import Image
    import hashlib
    changed = OUT/'changed'
    shutil.rmtree(changed, ignore_errors=True)
    shutil.copytree(folder/'session/reference', changed, ignore=shutil.ignore_patterns('game', 'memory', 'fb', '*.txt'))
    path = changed/'frames/virgin_logo.png'
    image = Image.open(path).convert('RGB')
    red, green, blue = image.getpixel((160, 199))
    image.putpixel((160, 199), (red ^ 4, green, blue))
    image.save(path)
    info = json.loads((changed/'reference.json').read_text())
    info['frames']['virgin_logo'] = hashlib.sha256(path.read_bytes()).hexdigest()
    (changed/'reference.json').write_text(json.dumps(info))
    _, rows, _, _ = play(program, 'session', changed, OUT/'rejection', ['westwood_logo', 'virgin_logo'],
                         'virgin_logo')
    return rows.get('westwood_logo', {}).get('pixels') == 0 and rows.get('virgin_logo', {}).get('pixels') == 1


def main():
    names = [name for name in sys.argv[1:] if name != '--record'] or list(STILL)
    if '--record' in sys.argv[1:]:
        with ThreadPoolExecutor(8) as pool:
            return max(pool.map(record, names))
    missing = [name for name in names if not (REFERENCES/name/'reference/reference.json').is_file()]
    if missing or not (GAME/'DUNE.PAK').is_file():
        print('NOT RUN: %s' % ('no recording of %s in %s; see --record' % (', '.join(missing), REFERENCES)
                               if missing else 'no game files in %s' % GAME))
        return 77
    sys.path.insert(0, str(HERE))
    os.environ['DUNE2_PORT_BUILD'] = str(OUT)
    import program_check as program
    tree = program.adaptations.prepare(program.adaptations.translator())
    program.adaptations.check_translation(tree, program.adaptations.config())
    port = program.build(tree, 'plain', 'OFF')
    failed = list(program.failures)
    with ThreadPoolExecutor(AT_ONCE) as pool:
        jobs = {name: pool.submit(slots.placed, play, port, name, REFERENCES/name/'reference', OUT/'sessions'/name, STILL[name])
                for name in names}
        changed = pool.submit(slots.placed, rejection, port, REFERENCES) if 'session' in names else None
        for name, job in jobs.items():
            status, rows, last, stopped = job.result()
            still = STILL[name]
            equal = [point for point in still if rows.get(point, {}).get('pixels') == 0]
            print('%s: %s; %d of %d still screens equal' % (name, last.split(';')[0], len(equal), len(still)))
            for line in stopped:
                print('  '+line)
            for point in still:
                if point not in equal:
                    print('  NOT EQUAL %s: %s' % (point, rows.get(point, 'not reached')))
            print('  others, pixels: '+', '.join('%s %d' % (point, row['pixels']) for point, row in rows.items()
                                                if point not in still), flush=True)
            if status or len(equal) != len(still):
                failed.append(name)
    if changed:
        good = changed.result()
        print('rejection: one changed pixel of virgin_logo is %s' % ('found' if good else 'NOT FOUND'))
        if not good:
            failed.append('rejection')
    print('%d sessions, %s' % (len(names), 'failed: '+', '.join(map(str, failed)) if failed else 'all pass'))
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
