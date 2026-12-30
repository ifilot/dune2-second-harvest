#!/usr/bin/env python3
"""The translator under a long TMPDIR.

  python3 tests/native/lower/tmpdir_check.py

run_all.py gives every check a TMPDIR of its own
(build/dune2/port-checks/NAME/tmp), and Python's process pool binds a
socket under TMPDIR, whose path may have 107 bytes. The translator moves
that socket to a short directory (pool_directory of
tools/dune2_port_lower.py). Shown here:
  - with a TMPDIR of 76, 80 and 120 bytes a pool made after pool_directory
    works, its socket directory is not under TMPDIR, and a worker's
    temporary files still are;
  - the translator translates the whole program (--all) under a TMPDIR of
    80 and of 120 bytes.
Rejection: a pool without pool_directory under the TMPDIR of 80 bytes
fails with "AF_UNIX path too long". A Python that does not fail there
shows no rejection; the line says so and the check does not fail for it.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
TOOL = ROOT / 'tools/dune2_port_lower.py'
BUILD = Path(os.environ.get('DUNE2_PORT_BUILD') or ROOT / 'build/dune2/tmpdir-check')

PROBE = '''
import sys, tempfile
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0, %r)
if __name__ == '__main__':
    if sys.argv[1] == 'fixed':
        import dune2_port_lower
        dune2_port_lower.pool_directory()
    import multiprocessing.util
    with ProcessPoolExecutor(2) as pool:
        print('pool', list(pool.map(abs, [-1, -2])), list(pool.map(tempfile.mkdtemp, ['w-']))[0])
    print('socket', multiprocessing.util.get_temp_dir())
'''


def long_directory(base, length):
    """A directory under base whose path has exactly that many bytes."""
    base = str(base)
    room = length - len(base) - 1
    if room < 1:
        raise SystemExit('the build folder is too long for a TMPDIR of %d bytes: %s' % (length, base))
    parts = []
    while room > 0:
        take = min(room, 100)
        if room - take == 1:        # a separator needs a name behind it
            take -= 1
        parts.append('t' * take)
        room -= take + 1
    path = Path(base).joinpath(*parts)
    path.mkdir(parents=True, exist_ok=True)
    assert len(str(path)) == length, (len(str(path)), length)
    return path


def run(command, tmpdir):
    done = subprocess.run(command, cwd=ROOT, env=dict(os.environ, TMPDIR=str(tmpdir)), stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT)
    return done.returncode, done.stdout.decode(errors='replace')


def main():
    shutil.rmtree(BUILD, ignore_errors=True)
    BUILD.mkdir(parents=True)
    # The lengths are those of TMPDIR itself, so the base must be short.
    base = Path(tempfile.mkdtemp(prefix='lw', dir='/tmp'))
    failures = 0
    try:
        probe = BUILD / 'probe.py'
        probe.write_text(PROBE % str(ROOT / 'tools'))
        for length in (76, 80, 120):
            tmpdir = long_directory(base / 'a', length)
            status, text = run([sys.executable, str(probe), 'fixed'], tmpdir)
            lines = dict(line.split(' ', 1) for line in text.splitlines() if line.startswith(('pool ', 'socket ')))
            ok = (status == 0 and lines.get('pool', '').startswith('[1, 2] ' + str(tmpdir) + '/')
                  and 'socket' in lines and not lines['socket'].startswith(str(tmpdir)))
            print('%s TMPDIR of %d bytes: the pool works, its socket lies in %s, a worker\'s files under TMPDIR'
                  % ('ok  ' if ok else 'FAIL', length, lines.get('socket', '?')))
            if not ok:
                print(text[-600:])
            failures += not ok
        for length in (80, 120):
            tmpdir = long_directory(base / 'b', length)
            status, text = run([sys.executable, str(TOOL), '--all', '--out', str(BUILD / ('out%d' % length))], tmpdir)
            ok = status == 0 and '"lowered": 103' in text and '"errors": 0' in text
            print('%s TMPDIR of %d bytes: the translator ends with status %d%s'
                  % ('ok  ' if ok else 'FAIL', length, status, ', 103 files lowered' if ok else ''))
            if not ok:
                print(text[-600:])
            failures += not ok
        status, text = run([sys.executable, str(probe), 'plain'], long_directory(base / 'c', 80))
        if 'AF_UNIX path too long' in text:
            print('ok   rejection: a pool without pool_directory under the TMPDIR of 80 bytes: AF_UNIX path too long')
        elif status == 0:
            print('     rejection not shown: this Python (%s) makes its pool under a TMPDIR of 80 bytes'
                  % sys.version.split()[0])
        else:
            print('FAIL rejection: another error\n' + text[-600:])
            failures += 1
    finally:
        shutil.rmtree(base, ignore_errors=True)
    print('%d failures' % failures)
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
