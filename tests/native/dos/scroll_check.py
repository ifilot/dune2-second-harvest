#!/usr/bin/env python3
"""How fast the map scrolls in the port, against recordings of the original.

  python3 tests/native/dos/scroll_check.py [--record]

--record makes the recordings (dos_probe.py with samples at every tick) in
build/dune2/scroll/NAME/reference; DUNE2_SCROLL_REFERENCES names another
folder of the same form. Without them the check is not run (status 77).

In the sessions scroll_small, scroll_large (one unit) and the same with 56
units (_units) the button is held for three seconds at each border of the
map; the program scrolls a tile in every pass of the main loop, so that the
speed is that of the drawing. In scroll_auto the pointer rests there without a
button, and the clock sets the pace. The tiles that the view has moved are
divided by the time it took, over all borders of a session. The port has to be
within TOLERANCE of DOS; two recordings of DOS differ by a few hundredths.
Rejection: with -DCOST_OFF, where the drawing takes no time, each session with
the button has to fail."""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
import slots  # noqa: E402
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
REFERENCES = Path(os.environ.get('DUNE2_SCROLL_REFERENCES', ROOT/'build/dune2/scroll'))
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT/'build/dune2/scroll-check'))
SESSIONS = ROOT/'tests/dune2/play_session'
HELD = 'scroll_small', 'scroll_small_units', 'scroll_large', 'scroll_large_units'
NAMES = HELD+('scroll_auto',)
TOLERANCE = .20
PAUSE = 250             # milliseconds; without a button a step comes every 183
DIRECTIONS = {(1, 0): 'right', (-1, 0): 'left', (0, 1): 'down', (0, -1): 'up'}


def runs(path):
    """[direction, tiles, milliseconds] for each stretch of steps in one direction."""
    rows, found, last = [], [], None
    for line in Path(path).read_text().splitlines():
        row = line.split()
        if len(row) >= 7:
            rows.append((int(row[0]), int(row[6])))
    for time, view in rows:
        if last and view != last[1]:
            across, down = (view & 63)-(last[1] & 63), (view >> 6)-(last[1] >> 6)
            if bool(across) != bool(down):
                way = DIRECTIONS[(across > 0)-(across < 0), (down > 0)-(down < 0)]
                if not found or found[-1][0] != way or time-found[-1][3] > PAUSE:
                    found.append([way, 0, time, time])      # its first step counts from here on
                else:
                    found[-1][1] += abs(across+down)
                    found[-1][3] = time
        last = time, view
    return [(way, tiles, end-begin) for way, tiles, begin, end in found if tiles >= 4]


def speed(found):
    return 1000*sum(row[1] for row in found)/max(1, sum(row[2] for row in found))


def record(name):
    done = subprocess.run([sys.executable, str(HERE/'dos_probe.py'), '--session', str(SESSIONS/(name+'.json')),
                           '--every', '.5', '--out-dir', str(ROOT/'build/dune2/scroll'/name)], capture_output=True, text=True)
    print('%-20s %s' % (name, ((done.stdout or done.stderr).strip().splitlines() or ['no output'])[-1]), flush=True)
    return done.returncode


def play(program, name, out):
    done = subprocess.run([sys.executable, str(HERE/'host_session.py'), '--program', str(program), '--samples',
                           '--session', str(SESSIONS/(name+'.json')), '--reference', str(REFERENCES/name/'reference'),
                           '--out-dir', str(out/name)], capture_output=True, text=True)
    samples = out/name/'run1.samples'
    return done.returncode, runs(samples) if samples.is_file() else [], (done.stdout+done.stderr).strip()[-300:]


def main():
    if '--record' in sys.argv[1:]:
        (ROOT/'build/dune2/scroll').mkdir(parents=True, exist_ok=True)
        with ThreadPoolExecutor(5) as pool:
            return max(pool.map(record, NAMES))
    missing = [name for name in NAMES if not (REFERENCES/name/'reference/samples.txt').is_file()]
    if missing or not (ROOT/'binaries/game-v1.0/DUNE.PAK').is_file():
        print('NOT RUN: no game files, or no recording of %s in %s; see --record' % (', '.join(missing), REFERENCES))
        return 77
    sys.path.insert(0, str(HERE))
    os.environ['DUNE2_PORT_BUILD'] = str(OUT)
    import program_check as program
    tree = program.adaptations.prepare(program.adaptations.translator())
    program.adaptations.check_translation(tree, program.adaptations.config())
    port = program.build(tree, 'plain', 'OFF')
    program.OPTIONS = [*program.OPTIONS, '-DCMAKE_C_FLAGS=-DCOST_OFF']
    free = program.build(tree, 'free', 'OFF')
    failed = list(program.failures)
    with ThreadPoolExecutor(slots.AT_ONCE) as pool:
        good = {name: pool.submit(slots.placed, play, port, name, OUT/'sessions') for name in NAMES}
        bad = {name: pool.submit(slots.placed, play, free, name, OUT/'free-sessions') for name in HELD}
        for name in NAMES:
            dos = runs(REFERENCES/name/'reference/samples.txt')
            status, found, last = good[name].result()
            ratio = speed(found)/speed(dos)
            print('%-20s tiles a second: DOS %6.1f, port %6.1f (%+.0f %%)' % (name, speed(dos), speed(found), 100*(ratio-1)))
            for label, rows in ('DOS', dos), ('port', found):
                print('    %-5s %s' % (label, ', '.join('%s %d' % (way, 1000*tiles/max(1, time))
                                                        for way, tiles, time in rows)), flush=True)
            if status:
                print('    the session fails: '+last)
            if status or len(found) != len(dos) or abs(ratio-1) > TOLERANCE:
                failed.append(name)
            if name in bad:
                _, found, _ = bad[name].result()
                fast = speed(found)/speed(dos)
                # Nothing found: the whole way within a tick.
                caught = not found or abs(fast-1) > TOLERANCE
                print('    without the cost of drawing: %s, %s' % (
                    '%.0f' % speed(found) if found else 'over a thousand', 'found' if caught else 'NOT FOUND'), flush=True)
                if not caught:
                    failed.append(name+' rejection')
    print('%d sessions, tolerance %.0f %%, %s' % (len(NAMES), 100*TOLERANCE,
                                                  'failed: '+', '.join(map(str, failed)) if failed else 'all pass'))
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
