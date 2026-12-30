#!/usr/bin/env python3
"""slots.py: the parts of the checks side by side.

  python3 tests/native/dos/slots_check.py

  each   gives results and output in the order of the jobs, not more at a time
         than asked for, and notices a part that raises, that exits and that is
         killed, and does the others all the same
  one    lets no more work at a time than there are places, over several
         programs; the own place of a program needs none of the others; a
         program that is killed gives its place back"""
import contextlib
import io
import os
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.dont_write_bytecode = True
import slots  # noqa: E402

HERE = Path(__file__).resolve().parent
failures = []


def check(good, text):
    if not good:
        failures.append(text)
        print('FAIL: ' + text)


def work(log, number, seconds):
    """Writes when it begins and ends: the most lines open at once is how many ran."""
    for mark in '+-':
        file = os.open(log, os.O_WRONLY | os.O_APPEND)
        os.write(file, mark.encode())
        os.close(file)
        if mark == '+':
            time.sleep(seconds)
    print('part %d' % number)
    return number * number


def most(log):
    now = high = 0
    for mark in Path(log).read_text():
        now += 1 if mark == '+' else -1
        high = max(high, now)
    check(now == 0, 'a part did not end')
    return high


def bad(how):
    print('before')
    if how == 'raise':
        raise ValueError('as planned')
    if how == 'exit':
        sys.exit('a message')
    if how == 'leave':
        sys.exit(0)
    os.kill(os.getpid(), signal.SIGKILL)


def quiet(function, *arguments):
    kept = io.StringIO()
    with contextlib.redirect_stdout(kept):
        try:
            result = function(*arguments)
        except SystemExit as end:
            result = end
    return result, kept.getvalue()


def main():
    if len(sys.argv) > 1:       # a program of its own, for the test of one()
        slots.each([(work, sys.argv[1], n, .05) for n in range(int(sys.argv[2]))], 8)
        return 0
    os.environ.pop('DUNE2_SLOTS', None)
    with tempfile.TemporaryDirectory(prefix='slots-') as folder:
        log = Path(folder, 'log')
        log.write_text('')
        # The first take longest: they end last.
        result, text = quiet(slots.each, [(work, log, n, .3 - .03 * n) for n in range(10)], 4)
        check(result == [n * n for n in range(10)], 'each: results %r' % (result,))
        check(text == ''.join('part %d\n' % n for n in range(10)), 'each: output %r' % text)
        check(most(log) == 4, 'each: %d at a time, not 4' % most(log))
        for how, said in (('raise', 'ValueError: as planned'), ('exit', 'a message'), ('leave', 'must return'),
                          ('kill', 'signal 9')):
            log.write_text('')
            end, text = quiet(slots.each, [(work, log, 0, 0), (bad, how), (work, log, 2, 0)])
            check(isinstance(end, SystemExit) and '1 of 3 parts' in str(end.code) and how in str(end.code),
                  'each: a part that fails (%s) is not noticed: %r' % (how, end))
            check(said in text and log.read_text().count('-') == 2, 'each: %s: %r' % (how, text))

        places = Path(folder, 'places')
        places.mkdir()
        for n in range(3):
            (places / str(n)).touch()
        environment = dict(os.environ, DUNE2_SLOTS=str(places))
        programs, begun = 4, time.time()
        log.write_text('')
        started = [subprocess.Popen([sys.executable, __file__, log, '12'], env=environment, stdout=subprocess.DEVNULL)
                   for _ in range(programs)]
        check(not any(program.wait() for program in started), 'one: a program failed')
        high = most(log)
        check(programs <= high <= programs + 3, 'one: %d at a time with %d programs and 3 places' % (high, programs))
        print('one: %d parts of %d programs, at most %d at a time, %.1f s' % (12 * programs, programs, high,
                                                                              time.time() - begun))
        # All places taken by one that is then killed.
        holder = subprocess.Popen([sys.executable, '-c', 'import slots, sys, time\n'
                                   'held = [slots.take(sys.argv[1]) for _ in range(3)]\nprint("held", flush=True)\n'
                                   'time.sleep(60)', str(places)], cwd=HERE, stdout=subprocess.PIPE)
        holder.stdout.readline()
        check(all(slots.lock(path) is None for path in places.iterdir()), 'one: a place that is taken can be taken')
        check(slots.free(places) == 0, 'free: %d places of none' % slots.free(places))
        holder.kill()
        holder.wait()
        check(slots.free(places) == slots.free(places) == 3, 'free: %d places of three' % slots.free(places))
        files = [slots.lock(path) for path in places.iterdir()]
        check(None not in files, 'one: a killed program keeps its place')
        for file in files:
            os.close(file)
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
