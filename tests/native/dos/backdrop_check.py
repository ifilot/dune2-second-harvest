#!/usr/bin/env python3
"""The battle behind the menu (src/native/dos/host/backdrop.c), without a window.

  python3 tests/native/dos/backdrop_check.py

Takes the target backdrop_checks of src/native from builds.py: the two engines,
the files of the launcher and tests/native/dos/backdrop_test.c. What reads the
real clock runs first, with nothing of this check beside it but the other
readers, which take a twentieth of a processor each; the rest side by side:
  pictures  every scenario comes to its battle and the pictures move; the
            next battle begins by itself, and the first scenario played again
            after the others has the pictures it had the first time; a second
            run of the program has the same ones; nothing is written
  clock     with the real clock no more than 20 pictures a second, and
            SLOWEST or more; a rate below that counts only when the machine
            had time for the battle, see judge(); without a caller the battle stands still and takes no
            processor time, and with one it goes on; two starts without a stop are refused
  after     the script of program_check.py, shortened (SCRIPT), played by classic100 and classic107
            after a battle that was stopped while it loaded, with pictures
            coming, while it stood still, and between two battles, gives the
            frames and the saved files that it gives without one
  stop      no stop takes longer than a second
Rejections: with the reset of the engine left out (backdrop_checks_no_reset)
`after` must fail, and a battle with 8 pictures a second (backdrop_checks_slow)
must be too slow; each differs from the good program in one file.
The good battle on a machine that is late (PULSE) must not be called slow.
backdrop_sanitized_check.py does this under the sanitizers.
Ends with 77 without the game."""
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.dont_write_bytecode = True
import builds  # noqa: E402
import launcher_check as launcher  # noqa: E402
import program_check as program  # noqa: E402
from adaptations_check import ROOT, check, failures  # noqa: E402

WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/backdrop'))
GAME = launcher.GAME
SCENARIOS = 3
ROUND = 5600     # pictures: 5212 are the three battles, then the first again
SLOWEST = 12 # pictures a second, of 20
DEAREST = 20 # ms of a processor for a picture, all of the battle in it: 3 alone, 6 at a load of 50
LATEST = 10  # of 100: with more the machine is too busy to say that the battle is slow
# The script of program_check.py with one minute of play in the mission in place of ten. Every frame
# has the digest of the state of the game (state in host/facts.c) and of the picture: a session
# that is the same there goes on the same.
SCRIPT = program.SCRIPT.replace('wait 600\n', 'wait 60\n')
assert SCRIPT != program.SCRIPT
LONGEST = 1  # seconds for a stop: it takes 2 ms, but the suite runs beside this
# Runs a program for 50 ms of every 200, as a machine that is far too busy.
PULSE = '''
import signal, subprocess, sys, time
program = subprocess.Popen(sys.argv[1:])
while program.poll() is None:
    program.send_signal(signal.SIGSTOP)
    time.sleep(.15)
    program.send_signal(signal.SIGCONT)
    time.sleep(.05)
sys.exit(program.returncode)
'''
# Where the battle is when it is stopped.
MOMENTS = {
    'at once': 'start stop',
    'loading': 'start sleep 60 stop start sleep 140 stop',
    'fighting': 'start take 100 stop',
    'standing still': 'start take 40 sleep 600 stop',
    'the second battle': 'fast start take {first} stop',
    'between two battles': 'fast start take {between} sleep 40 stop',
}


def programs(*names, build='launcher', flags=''):
    """Copies of the targets in this check's folder: another check may link them anew."""
    out = builds.launcher(build, *['-DCMAKE_C_FLAGS=' + flags] * bool(flags), targets=names)
    WORK.mkdir(parents=True, exist_ok=True)
    return [Path(shutil.copy(out / name, WORK / ('%s-%s' % (build, name)))) for name in names]


def play(exe, name, commands, timeout=1800, before=(), script=SCRIPT, **environment):
    """(status, lines of the output, errors, what lies in the folder afterwards)"""
    place = WORK / ('run-' + re.sub(r'\W+', '-', name))
    shutil.rmtree(place, ignore_errors=True)
    place.mkdir(parents=True)
    options = []
    if 'play' in commands.split():
        (place / 'script.txt').write_text(script)
        options = ['--', '--headless', '--virtual-clock', '--script', 'script.txt']
    done = subprocess.run([*before, exe, GAME, *commands.split(), *options],
                          cwd=place, capture_output=True, text=True, errors='replace', timeout=timeout,
                          env=dict(os.environ, DISPLAY='', WAYLAND_DISPLAY='', **environment))
    (place / 'errors.txt').write_text(done.stderr)
    for stopped in re.findall(r'^stopped in (\S+) s', done.stderr, re.M):
        check(float(stopped) < LONGEST or environment, '%s: the stop took %s s' % (name, stopped))
    files = {str(p.relative_to(place)): p.read_bytes() for p in place.rglob('*') if p.is_file()
             and p.name not in ('script.txt', 'errors.txt')}
    return done.returncode, done.stdout.splitlines(), done.stderr, files


def pictures(lines):
    """[(battle, sum)]"""
    return [(int(w[3]), w[4]) for w in map(str.split, lines) if w[0] == 'picture']


def check_pictures(exe):
    """The numbers of the pictures of one round of battles, by battle."""
    status, lines, errors, files = play(exe, 'pictures', 'fast start take %d stop' % ROUND)
    seen = {}
    for battle, digest in pictures(lines):
        seen.setdefault(battle, []).append(digest)
    check(status == 0 and list(seen) == list(range(1, SCENARIOS + 2)), 'pictures: exit %d, battles %s\n%s' % (
        status, list(seen), errors[-500:]))
    check(not files, 'the battle wrote %s' % sorted(files))
    for battle in range(1, SCENARIOS + 1):
        one = seen.get(battle, [])
        check(len(one) > 600 and len(set(one)) > .9 * len(one), 'battle %d: %d pictures, %d of them different' % (
            battle, len(one), len(set(one))))
    check(len({tuple(one[:20]) for one in seen.values()}) == SCENARIOS, 'the scenarios look alike')
    again = seen.get(SCENARIOS + 1, [])
    check(len(again) > 300 and again == seen[1][:len(again)], 'the first scenario is another one the second time')
    print('pictures: %s in the battles 1 to %d, then the first again' % (
        ', '.join(str(len(seen[b])) for b in range(1, SCENARIOS + 1)), SCENARIOS))
    return seen


def judge(measure, name, menu=5, hidden=3, tries=3, pause=20, hasty=False):
    """The speed of a battle and what it costs, by measure(commands), which
    gives (status, lines, errors). A machine that is busy with other things
    makes any battle slow, so a thread beside it measures how late it wakes.
    A low rate is a fault only if the machine was on time. After a low one it
    is tried again, twice, when the others may have ended; hasty, for a battle
    that is to be found slow, not once that is certain. True: fast enough,
    False: too slow, None: not to be said. What a picture costs in time of the
    processor does not depend on that and always counts."""
    slow = False
    for attempt in range(tries):
        # A second between the two: the last picture before it stands still belongs to neither, and
        # would be more than 1 of 100 of a short measurement on a machine that is late.
        status, lines, errors = measure('start take 1 menu %d sleep 1000 hidden %d take 3 stop' % (menu, hidden))
        shown = {line.split(':')[0]: line for line in lines if re.match('menu:|hidden:', line)}
        if status or len(shown) < 2 or len(pictures(lines)) != 4:
            check(False, '%s: exit %d, %s %s' % (name, status, shown, errors[-500:]))
            return False
        print('%s: first picture after %s; %s; and it goes on' % (
            name, re.search(r'in (\S+ s)', errors)[1], '; '.join(shown.values())))
        rate, share = float(shown['menu'].split()[1]), float(shown['menu'].split()[5])
        late = float(re.search(r'late (\S+)', shown['menu'])[1])
        check(float(shown['hidden'].split()[5]) < 1 < share, '%s: hidden it is not still' % name)
        check(share * 10 / max(rate, .1) < DEAREST, '%s: %.1f ms of a processor for a picture' % (name, share * 10 / max(rate, .1)))
        if rate >= SLOWEST:
            return True
        slow |= late < LATEST
        if slow and hasty:
            return False
        if attempt < tries - 1:
            time.sleep(pause)
    if not slow:
        print('NOT JUDGED: the speed, %s: %.1f pictures a second, but the machine was late each time (%d)' % (name, rate, tries))
    return False if slow else None


def check_clock(exe):
    status, lines, errors, _ = play(exe, 'clock', 'start start take 1 take 100 stop')
    took = [float(t) for t in re.findall(r'^\d+ pictures in (\S+) s', errors, re.M)]
    check(status == 0 and lines[:2] == ['start 1', 'start 0'], 'clock: exit %d, %s' % (status, lines[:2]))
    check(len(took) == 2 and 100 / 20.5 < took[1], '100 pictures in %s s' % took[1:])
    print('clock: the first picture after %.2f s, 100 more in %.2f s' % tuple(took))


def check_speed(exe, slow):
    """All on the real clock."""
    def measured(program, name, **how):
        return lambda commands: play(program, name, commands, **how)[:3]
    _, good, bad, late = builds.together(
        lambda: check_clock(exe),
        lambda: judge(measured(exe, 'cost'), 'Linux'),
        lambda: judge(measured(slow, 'slow'), 'rejection, 8 a second', pause=0, hasty=True),
        lambda: judge(measured(exe, 'late', before=(sys.executable, '-c', PULSE)), 'on a machine that is late', 2, 2, 1))
    check(good is not False, 'the battle is too slow')
    check(bad is not True, 'rejection: 8 pictures a second are fast enough')
    print('rejection: a slow battle is %s' % ('noticed' if bad is False else 'NOT JUDGED on this busy machine'))
    check(late is None, 'the good battle on a machine that is late: %s' % late)


def session(lines, files):
    return [line for line in lines if re.match('frame|played', line)], files


def after(exe, moments, name='after', timeout=1800, **environment):
    """{moment: job} for sessions(): the two engines after a battle that was
    stopped at each moment, and `without` one. A moment that needs the number of
    pictures in the first battle, {first}, is given it by the caller."""
    def job(moment, commands):
        status, lines, errors, files = play(exe, name + '-' + moment, commands + ' play classic100 play classic107', timeout,
                                            **environment)
        return status, session(lines, files), errors
    return {moment: lambda moment=moment, commands=commands: job(moment, commands)
            for moment, commands in {'without': '', **moments}.items()}


def sessions(ran):
    """What `after` ran: the moments after which the session is another one than without a battle, and that one."""
    status, wanted, errors = ran.pop('without')
    check(status == 0 and len(wanted[0]) == 16 and len(wanted[1]) > 3, 'without: exit %d, %d lines, %d files\n%s' % (
        status, len(wanted[0]), len(wanted[1]), errors[-500:]))
    return [moment for moment, (status, got, _) in ran.items() if status or got != wanted], wanted


def main():
    if not (GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % GAME)
        return 77
    exe, broken, slow = programs('backdrop_checks', 'backdrop_checks_no_reset', 'backdrop_checks_slow')
    check_speed(exe, slow)

    def round_first():
        """The pictures, and then the two moments that need their number."""
        seen = check_pictures(exe)
        count = len(seen.get(1, []))
        jobs = after(exe, {name: commands.format(first=count + 50, between=count) for name, commands in MOMENTS.items()
                           if '{' in commands})
        jobs.pop('without')
        return seen, dict(zip(jobs, builds.together(*jobs.values())))
    jobs = after(exe, {name: commands for name, commands in MOMENTS.items() if '{' not in commands})
    rejected = after(broken, {name: MOMENTS[name] for name in ('loading', 'fighting')}, 'no-reset')
    (seen, more), again, *ran = builds.together(
        round_first, lambda: play(exe, 'pictures-again', 'fast start take 400 stop')[1], *jobs.values(), *rejected.values())
    check([digest for _, digest in pictures(again)] == seen.get(1, [])[:400], 'another run has other pictures')
    wrong, wanted = sessions({**dict(zip(jobs, ran)), **more})
    check(not wrong, 'another session after a battle that was stopped: %s' % wrong)
    print('after: %d frames and %d files of classic100 and classic107 are the same after a battle stopped %s' % (
        sum(line.startswith('frame') for line in wanted[0]), len(wanted[1]), ', '.join(MOMENTS)))
    wrong, _ = sessions(dict(zip(rejected, ran[len(jobs):])))
    moments = [name for name in rejected if name != 'without']
    check(wrong == moments, 'rejection: without the reset the session is the same after %s' % (set(moments) - set(wrong)))
    print('rejection: without the reset another session after each of %s' % ', '.join(moments))
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
