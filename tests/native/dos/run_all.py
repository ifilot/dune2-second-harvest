#!/usr/bin/env python3
"""Run every check of the port's handwritten library.

  python3 tests/native/dos/run_all.py [-j N] [--changed] [name ...]

Finds tests/native/dos/*_check.py, tests/native/rtl/check.py and
tests/native/original_data_check.py, runs them in
parallel and prints one line for each and a total. Each check gets a directory
of its own under build/dune2/port-checks through DUNE2_PORT_BUILD; its output
is kept there in output.txt. Exit status 1 if any check fails. A check that ends
with status 77 lacks something it needs (another package, a tool): it counts as
not run, neither passed nor failed.

A name selects checks by their file name without _check.py ("rtl" for the
library).

The checks that took longest the last time start first. Half as many run at
a time as the machine has processors (-j says another number), because the
large ones spread their own work; when places stay free, more start. All
work of all checks together keeps to one place for each processor: a check
has one, and each part of its work beside the first takes another (slots.py,
which a new check with parts should use: slots.each for functions, slots.one
around a program). Only what a build or a translation spreads is not counted.

--changed runs only the checks whose inputs differ from those of their last
passed run, and prints the others as "kept" with the line of that run. The
inputs of a check are every tracked file of the tree as it stands, except
notes (docs/, *.md, top-level *.txt), other checks' scripts that it does
not import, and, for a check that does not read the launcher, the launcher's
files (LAUNCHER_FILES below); and the folders of recordings and the tools that the
environment names. A check counts as reading the launcher when it or a script
it imports names one of LAUNCHER_WORDS; --classes prints the two classes.
Without --changed every check runs. A kept line is not a run: quote it as
"passed on its last run, inputs unchanged".

The checks are of four kinds (REGRESSION, LAUNCHER and PLATFORM below, --kinds
prints them):
  regression  the translated game against its own stored results: it builds, it
              plays the scripts to the stored sums of picture and state, its
              tables are as they were. Says "nothing has changed since the
              port was last compared with the original", not "the port is as
              the original".
  launcher    the menu, the battle behind it, the versions and the files of
              the game in the one executable, against their stored results.
  original    the port against the original: recordings of DOS, the original's
              routines under the emulator, lines compiled by Borland C++.
  platform    the same program elsewhere or under a stricter build: Windows,
              the sanitizers, every index checked.
--quick runs the regression kind (not the launcher: --kind launcher), and of play only the plain program
(PLAY_ONLY=plain). A stored sum of the regression kind may be written anew
only on a tree on which the original kind has passed: see docs/classic.md.

A check that fails beside the others is run once more by itself when all have
ended: some wait on the real clock (a window under Xvfb) or need a planted
race to happen, and a loaded machine fails them. Its first failure stays in
the output, the line of the second run says "alone", and the total counts it
apart; a fault of the program fails both times. --once leaves that out.

A compiler launcher (a compile cache) is used when DUNE2_COMPILER_LAUNCHER
names one; the total says so.
"""
import argparse
import ast
import contextlib
import functools
import hashlib
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

sys.dont_write_bytecode = True
import slots  # noqa: E402

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = ROOT / 'build/dune2/port-checks'
LIMIT = 5400           # seconds for one check; play and dos_compare need 10 minutes, 40 beside other work


def checks():
    found = {path.name.removesuffix('_check.py'): path for path in HERE.glob('*_check.py')}
    del found['host_clock']             # part of host_check.py
    found['rtl'] = ROOT / 'tests/native/rtl/check.py'
    found['original_data'] = ROOT / 'tests/native/original_data_check.py'
    return dict(sorted(found.items()))


RESULTS = OUT / 'results'
REGRESSION = ('adaptations adaptations_v107 alfx builds host library machine play program program_v107 questions '
              'sounddrv_output').split()
LAUNCHER = 'backdrop camera classic107plus launcher original_data store_folder'.split()
PLATFORM = 'backdrop_sanitized bounds_play launcher_sanitized windows windows_backdrop windows_launcher'.split()
QUICK = False


def kind(name):
    return ('regression' if name in REGRESSION else 'launcher' if name in LAUNCHER else
            'platform' if name in PLATFORM else 'original')
NOTES = re.compile(r'^(docs/|[^/]*\.(txt|md)$|.*\.md$)')
LAUNCHER_FILES = re.compile(r'^(src/native/app/|src/native/patches/|src/native/CMakeLists\.txt$|src/native/README|'
                      r'tests/native/(menu|store|rules|with_game)[^/]*$|tests/native/CMakeLists\.txt$|'
                      r'tools/dune2_(store_patch|classic107plus)\.py$)')
LAUNCHER_WORDS = re.compile(r"native/app|native/patches|'src/native'|store_check|dune2_store_patch|"
                            r"dune2_classic107plus")
FOLDERS = ('DUNE2_DOS_REFERENCES', 'DUNE2_SOUND_RECORDINGS', 'DUNE2_SCROLL_REFERENCES', 'DUNE2_PIN_REFERENCES')
SETTINGS = ('DOS_TOOLCHAIN', 'DOSBOX', 'PORT_LOWER', 'DUNE2_REFERENCE', 'SETUP_REFERENCE', 'CC', 'CFLAGS')
PLACES = (HERE, ROOT / 'tests/native', ROOT / 'tests/native/lower', ROOT / 'tests/native/rtl', ROOT / 'tools')


@functools.lru_cache(None)
def script(path):
    """(text, the scripts of the tree that it imports): asked for by nearly every check."""
    text, found = path.read_text(), []
    try:
        tree = ast.parse(text)
    except SyntaxError:
        return text, ()
    for node in ast.walk(tree):
        names = ([a.name for a in node.names] if isinstance(node, ast.Import) else
                 [node.module] if isinstance(node, ast.ImportFrom) and node.module else [])
        for name in names:
            for place in (path.parent,) + PLACES:
                if (place / (name.split('.')[0] + '.py')).is_file():
                    found.append(place / (name.split('.')[0] + '.py'))
                    break
    return text, tuple(dict.fromkeys(found))


def scripts_of(path, seen=None):
    """The script and every script of the tree that it imports, with their text."""
    seen = {} if seen is None else seen
    if path not in seen:
        seen[path], imported = script(path)
        for other in imported:
            scripts_of(other, seen)
    return seen


def reads_launcher(path):
    return any(LAUNCHER_WORDS.search(text) for text in scripts_of(path).values())


class Inputs:
    """What the checks read, hashed once."""

    def __init__(self):
        listed = subprocess.run(['git', 'ls-files', '-z'], cwd=ROOT, capture_output=True, check=True).stdout
        self.files = {}
        for name in listed.decode().split('\0'):
            path = ROOT / name
            if name and not NOTES.match(name) and path.is_file():
                self.files[name] = hashlib.sha256(path.read_bytes()).hexdigest()
        for path in sorted((ROOT / 'binaries').rglob('*')):         # the player's files: not tracked
            if path.is_file():
                self.files[path.relative_to(ROOT).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()
        outside = hashlib.sha256()
        for key in SETTINGS:
            outside.update(('%s=%s\n' % (key, os.environ.get(key, ''))).encode())
        for key in FOLDERS + ('build/dune2/dos-q', 'build/dune2/dos-q107'):
            folder = Path(os.environ.get(key, '')) if key in FOLDERS else ROOT / key
            outside.update(('%s\n' % key).encode())
            if key in FOLDERS and not os.environ.get(key):
                continue
            for path in sorted(folder.rglob('*')) if folder.is_dir() else []:
                if path.is_file():
                    status = path.stat()
                    outside.update(('%s %d %d\n' % (path.relative_to(folder), status.st_size,
                                                    status.st_mtime_ns)).encode())
        self.outside = outside.hexdigest()
        self.scripts = {str(path.relative_to(ROOT)) for path in HERE.glob('*.py')}
        self.scripts |= {'tests/native/rtl/check.py', 'tests/native/original_data_check.py'}

    def digest(self, path):
        own = {str(script.relative_to(ROOT)) for script in scripts_of(path)}
        launcher = reads_launcher(path)
        total = hashlib.sha256(self.outside.encode())
        for name, value in sorted(self.files.items()):
            if name in self.scripts and name not in own:
                continue
            if not launcher and LAUNCHER_FILES.match(name):
                continue
            total.update(('%s %s\n' % (name, value)).encode())
        return total.hexdigest()


def run(name, path, number=0):
    directory = OUT / name
    shutil.rmtree(directory, ignore_errors=True)
    (directory / 'tmp').mkdir(parents=True)
    environment = dict(os.environ, DUNE2_PORT_BUILD=str(directory / 'build'), TMPDIR=str(directory / 'tmp'))
    # WSL puts the folders of Windows into PATH, and cmake looks into each for every tool and library:
    # 9 s instead of 1, more than a minute while the Windows checks use the same way. No check needs them.
    environment['PATH'] = os.pathsep.join(folder for folder in environment.get('PATH', '').split(os.pathsep)
                                          if not folder.startswith('/mnt/'))
    if QUICK:
        environment['PLAY_ONLY'] = 'plain'
    launcher = os.environ.get('DUNE2_COMPILER_LAUNCHER')
    if launcher:
        environment.update(CMAKE_C_COMPILER_LAUNCHER=launcher, CMAKE_CXX_COMPILER_LAUNCHER=launcher)
        # ccache: take the included files from the compiler's dependency file. Otherwise it looks for
        # every file that a #line of a translated source names, relative to the build, and gives up.
        environment.setdefault('CCACHE_DEPEND', '1')
    if not PLACES_TO_WORK:
        return run_placed(name, path, directory, environment)
    environment['DUNE2_SLOTS'] = PLACES_TO_WORK[0]
    with TURNS[0].of(number):
        place = slots.take(PLACES_TO_WORK[0])
        try:
            return run_placed(name, path, directory, environment)
        finally:
            os.close(place)


class Turns:
    """Who may start: in the order of the numbers, one behind the other, when fewer
    than -j checks run, or when places stay free although so many do, because
    they are small or near their end. The first are the large ones."""

    def __init__(self, most):
        self.most, self.running, self.next, self.changed = most, 0, 0, threading.Condition()

    @contextlib.contextmanager
    def of(self, number):
        idle = 0
        with self.changed:
            while not STOPPED and (number != self.next or self.running >= self.most and idle < 3):
                self.changed.wait(.3)
                free = number == self.next and slots.free(PLACES_TO_WORK[0]) >= 3
                idle = idle + 1 if free else 0
            self.next, self.running = max(self.next, number + 1), self.running + 1
            self.changed.notify_all()
        try:
            yield
        finally:
            with self.changed:
                self.running -= 1
                self.changed.notify_all()


def run_placed(name, path, directory, environment):
    start, over = time.time(), []
    if STOPPED:
        return 'stopped', 0.0, ['stopped']
    # A session of its own: stop() ends a check with everything it has started. The output goes to
    # its file, so that wait4 can say what the check and all programs it waited for took of a processor.
    with open(directory / 'output.txt', 'wb') as output:
        child = subprocess.Popen([sys.executable, str(path)], cwd=ROOT, env=environment, start_new_session=True,
                                 stdin=subprocess.DEVNULL, stdout=output, stderr=subprocess.STDOUT)
        RUNNING.add(child.pid)
        late = threading.Timer(LIMIT, lambda: (over.append(True), end(child.pid)))
        late.start()
        _, code, used = os.wait4(child.pid, 0)
        late.cancel()
        child.returncode = os.waitstatus_to_exitcode(code)     # Popen need not wait any more
        RUNNING.discard(child.pid)
    status = 'stopped' if STOPPED else 'time' if over else child.returncode
    PROCESSOR[name] = used.ru_utime, used.ru_stime
    text = (directory / 'output.txt').read_bytes()
    shutil.rmtree(directory / 'tmp', ignore_errors=True)
    lines = [line for line in text.decode(errors='replace').splitlines() if line.strip()]
    return status, time.time() - start, lines


RUNNING, STOPPED = set(), []
PLACES_TO_WORK = []    # the folder of slots.py while checks run side by side
TURNS = []             # the Turns of this run
PROCESSOR = {}         # name: seconds of a processor in the program, and in the system for it


def end(group):
    try:
        os.killpg(group, signal.SIGTERM)
    except ProcessLookupError:
        pass


def stop(number, frame):
    """On SIGTERM and Ctrl-C: no further check starts, the running ones end
    with all their programs, and the run says that it was stopped."""
    STOPPED.append(number)
    for group in list(RUNNING):
        end(group)


@contextlib.contextmanager
def places_to_work():
    """One place for each processor: a check that runs has one, and each
    part of its work beside the first takes another (slots.py)."""
    with tempfile.TemporaryDirectory(prefix='dune2-places-') as folder:
        for number in range(os.cpu_count() or 1):
            Path(folder, str(number)).touch()
        PLACES_TO_WORK.append(folder)
        try:
            yield
        finally:
            PLACES_TO_WORK.clear()


def saved(name):
    try:
        return json.loads((RESULTS / (name + '.json')).read_text())
    except (OSError, ValueError):
        return {}


def main():
    start = time.time()
    parser = argparse.ArgumentParser(description='Run every check of the handwritten library of the port.')
    parser.add_argument('-j', type=int, default=max(1, (os.cpu_count() or 2) // 2), help='checks at a time')
    parser.add_argument('--changed', action='store_true', help='only the checks whose inputs have changed')
    parser.add_argument('--once', action='store_true', help='do not run a failed check again by itself')
    parser.add_argument('--quick', action='store_true', help='the regression kind, play with the plain program only')
    parser.add_argument('--kind', choices=('regression', 'launcher', 'original', 'platform'), action='append')
    parser.add_argument('--kinds', action='store_true', help='print the kind of every check')
    parser.add_argument('--classes', action='store_true', help='print which checks read the launcher')
    parser.add_argument('names', nargs='*')
    options = parser.parse_args()
    selected = checks()
    if options.classes:
        with_launcher = [name for name, path in selected.items() if reads_launcher(path)]
        print('read the launcher (%d): %s' % (len(with_launcher), ' '.join(with_launcher)))
        print('read the engines only (%d): %s' % (len(selected) - len(with_launcher),
                                                  ' '.join(name for name in selected if name not in with_launcher)))
        return 0
    if options.kinds:
        for which in ('regression', 'launcher', 'original', 'platform'):
            names = [name for name in selected if kind(name) == which]
            print('%s (%d): %s' % (which, len(names), ' '.join(names)))
        return 0
    strangers = [name for name in REGRESSION + LAUNCHER + PLATFORM if name not in selected]
    if strangers:
        sys.exit('a kind names a check that is not there: ' + ', '.join(strangers))
    global QUICK
    QUICK = options.quick
    wanted = (options.kind or []) + (['regression'] if options.quick else [])
    if wanted:
        selected = {name: path for name, path in selected.items() if kind(name) in wanted}
    if options.names:
        unknown = set(options.names) - set(selected)
        if unknown:
            sys.exit('no such check: ' + ', '.join(sorted(unknown)))
        selected = {name: selected[name] for name in options.names}
    RESULTS.mkdir(parents=True, exist_ok=True)
    inputs = Inputs()
    # Only play does less in a quick run (one program of two): its quick result is not its whole one.
    digests = {name: inputs.digest(path) + ('-quick' if QUICK and name == 'play' else '')
               for name, path in selected.items()}
    before = {name: saved(name) for name in selected}
    kept = [name for name in selected
            if options.changed and before[name].get('digest', '').replace('-quick', '' if name != 'play' else '-quick') in
            (digests[name], digests[name].replace('-quick', '')) and before[name].get('status') == 0]
    order = sorted((name for name in selected if name not in kept),
                   key=lambda name: -before[name].get('seconds', 1e9))
    failed, unrun = [], []
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    for name in kept:
        print('%-16s kept          %s' % (name, before[name].get('line', '')[:90]), flush=True)
    TURNS.append(Turns(options.j))
    with places_to_work(), ThreadPoolExecutor(options.j + (os.cpu_count() or 1) // 2) as pool:
        jobs = {pool.submit(run, name, selected[name], number): name for number, name in enumerate(order)}
        for job in as_completed(jobs):          # as they end: the longest started first and end last
            name = jobs[job]
            status, seconds, lines = job.result()
            ok = status == 0
            if status == 'stopped':
                failed.append(name)
                print('%-16s stopped' % name, flush=True)
                continue
            if status == 77:
                unrun.append(name)
            elif not ok:
                failed.append(name)
            if status != 'stopped':
                (RESULTS / (name + '.json')).write_text(json.dumps(
                    {'digest': digests[name], 'status': status, 'seconds': round(seconds, 1),
                     'processor': [round(t, 1) for t in PROCESSOR.get(name, ())],
                     'line': lines[-1] if lines else 'no output'}))
            print('%-16s %-4s %6.1f s %7.1f cpu  %s' % (
                name, 'ok' if ok else '-' if status == 77 else 'FAIL', seconds, sum(PROCESSOR.get(name, ())),
                lines[-1][:90] if lines else 'no output'), flush=True)
            if name in failed:
                for line in lines[-12:]:
                    print('    ' + line[:160])
    if STOPPED:
        print('STOPPED by signal %d: %d checks did not end' % (STOPPED[0], len(failed)))
        return 2
    alone = []
    for name in [] if options.once or len(order) < 2 else sorted(failed):
        status, seconds, lines = run(name, selected[name])
        print('%-16s %-4s %5.1f s  alone: %s' % (name, 'ok' if status == 0 else 'FAIL', seconds,
                                                lines[-1][:80] if lines else 'no output'), flush=True)
        if status == 0:
            alone.append(name)
            failed.remove(name)
            (RESULTS / (name + '.json')).write_text(json.dumps(
                {'digest': digests[name], 'status': 0, 'seconds': round(seconds, 1), 'alone': True,
                 'processor': [round(t, 1) for t in PROCESSOR.get(name, ())],
                 'line': lines[-1] if lines else 'no output'}))
    print('%d checks, %d passed%s, %d failed, %d not run; %.0f s, %.0f s of a processor%s' % (
        len(order), len(order) - len(failed) - len(unrun) - len(alone),
        ', %d more only when run alone (%s)' % (len(alone), ' '.join(alone)) if alone else '',
        len(failed), len(unrun), time.time() - start, sum(map(sum, PROCESSOR.values())),
        '; compiler launcher ' + os.environ['DUNE2_COMPILER_LAUNCHER'] if os.environ.get('DUNE2_COMPILER_LAUNCHER') else ''))
    if kept:
        print('%d more kept: passed on their last run, inputs unchanged' % len(kept))
    if unrun:
        print('not run: ' + ' '.join(unrun))
    if failed:
        print('failed: ' + ' '.join(sorted(failed)))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
