#!/usr/bin/env python3
"""tests/native/lower/bounds_play.py for both versions, so that run_all.py
runs it: the play scripts through the program with every index checked. A
place that leaves its object and is not in that file's table of known places
fails it (docs/classic.md, Outside the map).

  python3 tests/native/dos/bounds_play_check.py

PORT_LOWER names the checkout of the translator; without it, this one. Exit
status 77: a version lacks its game files or the translator, and no version
failed."""
import os
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import slots  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / 'tests/native/lower/bounds_play.py'


def play(version, *words):
    base = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/bounds-play-check'))
    environment = dict(os.environ, DUNE2_PORT_BUILD=str(base / version))
    environment.setdefault('PORT_LOWER', str(ROOT))
    done = subprocess.run([sys.executable, str(SCRIPT), *words], env=environment, capture_output=True, text=True)
    lines = (done.stdout + done.stderr).strip().splitlines()
    print('\n'.join(lines[-40:]))
    print('%s: status %d' % (version, done.returncode))
    return done.returncode


def main():
    statuses = slots.each([(play, 'v100'), (play, 'v107', '--v107')])
    failed = [status for status in statuses if status not in (0, 77)]
    print('bounds_play: v1.0 %s, v1.07 %s' % tuple(
        {0: 'no new place', 77: 'not run'}.get(status, 'FAILED') for status in statuses))
    if failed:
        return 1
    return 77 if 77 in statuses else 0


if __name__ == '__main__':
    sys.exit(main())
