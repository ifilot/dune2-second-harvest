#!/usr/bin/env python3
"""The battle behind the menu under the sanitizers.

  python3 tests/native/dos/backdrop_sanitized_check.py

AddressSanitizer and UBSan: a round of all scenarios, with the pictures that the
program without them has (PLAIN of them compared), and
the sessions of classic100 and classic107 after a battle that was stopped at
three of the moments of backdrop_check.py, which have to be those without one. Allowed
are the reports that program_check.py knows of the game itself, and unaligned
access. LeakSanitizer: many battles started and stopped leave no memory.
ThreadSanitizer: start, pictures, pause, stop at several moments, and classic100
as far as its title afterwards. It has to notice the program backdrop_checks_race,
whose thread reads plainly what stop() writes. That does not depend on luck: the
thread does nothing else until it has seen what was written, so no lock or other
call that would put the two in an order can lie between them.
All runs are side by side.
Ends with 77 without the game."""
import os
import re
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import backdrop_check as backdrop  # noqa: E402
import builds  # noqa: E402
import launcher_sanitized_check as sanitized  # noqa: E402
from adaptations_check import ROOT, check, failures  # noqa: E402

backdrop.WORK = WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/backdrop-sanitized'))
# ThreadSanitizer does not start with every address that the system may choose.
FIXED = ('setarch', '-R')
# Three of them: a session takes minutes here.
MOMENTS = {name: backdrop.MOMENTS[name] for name in ('loading', 'fighting', 'between two battles')}
THREADS = '-fsanitize=thread -fno-omit-frame-pointer'
PLAIN = 2500   # pictures, more than the first battle has
SHORT = 'start stop start sleep 300 stop start take 60 sleep 600 take 5 stop fast start take 50 stop'


def races(text):
    return sorted(set(re.findall(r'^SUMMARY: ThreadSanitizer: (.*)', text, re.M)))


def main():
    if not (backdrop.GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % backdrop.GAME)
        return 77
    exe, = backdrop.programs('backdrop_checks', build='launcher-sanitized', flags=sanitized.SAN)
    threads, broken = backdrop.programs('backdrop_checks', 'backdrop_checks_race', build='launcher-threads', flags=THREADS)

    # How many pictures the first battle has, from the program without a sanitizer: it takes seconds there.
    plain, = backdrop.programs('backdrop_checks')
    status, lines, errors, _ = backdrop.play(plain, 'plain', 'fast start take %d stop' % PLAIN)
    known = backdrop.pictures(lines)
    first = [battle for battle, _ in known].count(1)
    check(status == 0 and 600 < first < PLAIN, 'without a sanitizer: exit %d, %d pictures in the first battle\n%s' % (
        status, first, errors[-500:]))

    def whole_round():
        status, lines, errors, files = backdrop.play(exe, 'round', 'fast start take %d stop' % backdrop.ROUND, 3600,
                                                     **sanitized.ENV)
        shown = backdrop.pictures(lines)
        seen = [battle for battle, _ in shown]
        check(status == 0 and not files and max(seen, default=0) == backdrop.SCENARIOS + 1,
              'round: exit %d, %d pictures, files %s' % (status, len(seen), sorted(files)))
        sanitized.reports('round of battles', errors)
        check(shown[:PLAIN] == known, 'round: other pictures than without a sanitizer')

    def leaks():
        options = dict(sanitized.ENV, ASAN_OPTIONS='halt_on_error=0:detect_leaks=1')
        status, _, errors, _ = backdrop.play(exe, 'leaks', SHORT, **options)
        check(status == 0 and 'LeakSanitizer' not in errors, 'leaks: exit %d\n%s' % (status, errors[-1500:]))
        print('leaks: none after four battles')

    def raced():
        status, lines, errors, _ = backdrop.play(threads, 'threads', SHORT + ' play classic100', 5400, FIXED,
                                                 backdrop.launcher.VERIFY, TSAN_OPTIONS='halt_on_error=0')
        check(status == 0 and not races(errors), 'threads: exit %d, %s' % (status, races(errors)[:5]))
        check(sum(line.startswith('frame') for line in lines) == 1, 'threads: no session after the battles')

    def rejected():
        _, _, errors, _ = backdrop.play(broken, 'race', 'start sleep 300 stop', 5400, FIXED, TSAN_OPTIONS='halt_on_error=0')
        check(any('backdrop.c' in race for race in races(errors)), 'rejection: a race is not noticed\n%s' % errors[-1000:])

    jobs = backdrop.after(exe, {name: commands.format(between=first) for name, commands in MOMENTS.items()},
                          timeout=5400, **sanitized.ENV)
    # The longest first: six run at a time.
    ran = dict(zip(jobs, builds.together(*jobs.values(), whole_round, raced, leaks, rejected)))
    text = ''.join(errors for _, _, errors in ran.values())
    wrong, _ = backdrop.sessions(ran)
    check(not wrong, 'another session after a battle that was stopped: %s' % wrong)
    sanitized.reports('sessions after a battle', text)
    print('after: the sessions are the same after a battle stopped %s' % ', '.join(MOMENTS))
    print('threads: no race; one that was put in is noticed')
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
