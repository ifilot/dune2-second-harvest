#!/usr/bin/env python3
"""What builds.py keeps between the checks may not be old or damaged.

  python3 tests/native/dos/builds_check.py

  key       another byte in a source, a header, the file of adaptations or the
            translator gives another key, and the same tree the same
  kept      a translation that is there is taken without a run of the translator;
            the one that the other checks take now is what the translator makes
  damaged   one with a file changed, one with a file missing and one that was
            not finished are made anew (by a stand-in that copies the first)
  passed    the same of adaptations_check.keep, with a stand-in for the
            translator: another folder takes what was made in the first, with
            its own paths in the report; damage, another tool, header, source, file of
            settings or DUNE2_LOWER_BOUNDS, one with an error, and a check
            that wants it anew make it again
  older     a source in place of another, with a time before the last build,
            makes the build begin anew; one with a later time is left to ninja
  together  at most JOBS at a time, also with jobs that have jobs; every
            result in its place, what one prints in one piece, and a sys.exit()
            in a job ends the check
  xvfb      of eight servers that want one number, one gets it (xvfb.py)
The translator runs once, for v1.0, in a folder of its own."""
import contextlib
import io
import os
import shutil
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
import adaptations_check as adaptations  # noqa: E402
import builds  # noqa: E402
import xvfb  # noqa: E402
from adaptations_check import ROOT, check, failures  # noqa: E402

WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/builds'))


def check_key():
    copy = WORK / 'copy'
    shutil.copytree(ROOT / 'src/dune2', copy / 'src/dune2')
    shutil.copytree(ROOT / 'src/dune2-v107', copy / 'src/dune2-v107')
    shutil.copytree(ROOT / 'src/native/dos', copy / 'src/native/dos')
    (copy / 'tools').mkdir()
    for tool in (ROOT / 'tools').glob('dune2_port_*.py'):
        shutil.copy(tool, copy / 'tools')
    before = {version: builds.key(version) for version in builds.CONFIG}
    builds.ROOT = copy
    try:
        check(before == {version: builds.key(version) for version in builds.CONFIG}, 'key: a copy of the tree has another')
        changed = {'src/dune2/game/map.c': ('v100', 'v107'), 'src/dune2/include/g_data.h': ('v100', 'v107'),
                   'src/dune2-v107/include/gui.h': ('v107',), 'src/native/dos/include/port_helpers.h': ('v100', 'v107'),
                   'src/native/dos/adaptations.json': ('v100',), 'src/native/dos/adaptations-v107.json': ('v107',),
                   'src/native/dos/translate.py': ('v100', 'v107'), 'tools/dune2_port_emit.py': ('v100', 'v107')}
        for name, versions in changed.items():
            path = copy / name
            data = path.read_bytes()
            path.write_bytes(data + b'\n')
            for version in before:
                same = builds.key(version) == before[version]
                check(same == (version not in versions), 'key of %s with another %s' % (version, name))
            path.write_bytes(data)
    finally:
        builds.ROOT = ROOT
    print('key: %d changed files, each seen by the versions that read it' % len(changed))


def code(folder):
    """Every file but the report, in which the order of some lists is not fixed."""
    return {p.relative_to(folder): p.read_bytes() for p in folder.rglob('*') if p.is_file() and p.name != 'report.json'}


def check_kept(shared):
    runs, run, first = [], builds.subprocess.run, WORK / 'first'

    def counted(words, **options):
        if not any(str(word).endswith('translate.py') for word in words):
            return run(words, **options)
        runs.append(words)
        if first.is_dir():
            shutil.copytree(first, words[-1])
            return builds.subprocess.CompletedProcess(words, 0, '', '')
        return run(words, **options)

    others = builds.translated('v100')
    builds.SHARED = WORK / 'shared'
    builds.subprocess.run = counted
    try:
        folder = builds.translated('v100')
        made = folder.parent / (folder.name + '.txt')
        check(len(runs) == 1, 'kept: made with %d runs of the translator' % len(runs))
        check(builds.translated('v100') == folder and len(runs) == 1, 'kept: made again')
        good = code(folder)
        check(folder != others and good == code(others), 'kept: %s is not what the translator makes' % others)
        shutil.copytree(folder, first)
        file = sorted(folder.rglob('*.c'))[7]
        for what, damage in (('a changed file', lambda: file.write_bytes(file.read_bytes() + b' ')),
                             ('a missing file', file.unlink), ('a broken off run', made.unlink)):
            count = len(runs)
            damage()
            builds.translated('v100')
            check(len(runs) == count + 1 and code(folder) == good, 'damaged: %s is taken' % what)
    finally:
        builds.subprocess.run = run
        builds.SHARED = shared
    print('kept: taken without a run, and what the translator makes; %d damaged ones made anew' % (len(runs) - 1))


def check_passed(shared):
    runs, good = [], True

    def take(name, change=None, anew=False):
        """A tree of its own; whether the stand-in ran for it, and the folder."""
        tree, settings = WORK / 'passed' / name, WORK / 'passed' / (name + '.json')
        shutil.rmtree(tree, ignore_errors=True)
        for file in ('tools/dune2_port_a.py', 'src/native/dos/include/a.h', 'src/dune2/a.c'):
            (tree / file).parent.mkdir(parents=True)
            (tree / file).write_text('1')
        settings.write_text('1')
        if change:
            path = settings if change == 'settings' else tree / change
            path.write_text('2')
        out, count = tree / 'build/port/v100', len(runs)

        def make():
            runs.append(name)
            shutil.rmtree(out, ignore_errors=True)
            out.mkdir(parents=True)
            (out / 'a.c').write_text('made')
            (out / 'report.json').write_text('{"read": "%s/src/dune2/a.c"}' % tree)
            # as Python does beside the translator
            (tree / 'tools/__pycache__').mkdir(exist_ok=True)
            (tree / 'tools/__pycache__/a.pyc').write_text(str(len(runs)))
            return good
        _, there = adaptations.keep(tree, 'passed', [settings], make, anew)
        check((out / 'a.c').read_text() == 'made' and str(tree) in (out / 'report.json').read_text(),
              'passed: %s has not the files it should have' % name)
        check(there == (len(runs) == count), 'passed: %s is told wrongly where it is from' % name)
        return len(runs) > count, out

    builds.SHARED = WORK / 'shared'
    try:
        check(take('first', anew=True)[0] and not take('second')[0] and not take('first')[0],
              'passed: what a check has made anew is not taken by the next')
        check(take('second', anew=True)[0], 'passed: not made anew for the check that wants it')
        for change in ('tools/dune2_port_a.py', 'src/native/dos/include/a.h', 'src/dune2/a.c', 'settings'):
            check(take('other', change)[0], 'passed: taken with another %s' % change)
        before = os.environ.get('DUNE2_LOWER_BOUNDS')
        os.environ['DUNE2_LOWER_BOUNDS'] = 'another'
        check(take('second')[0], 'passed: taken with another DUNE2_LOWER_BOUNDS')
        del os.environ['DUNE2_LOWER_BOUNDS']
        if before is not None:
            os.environ['DUNE2_LOWER_BOUNDS'] = before
        check(not take('second')[0], 'passed: the first one is gone')
        for path in (WORK / 'shared/passed').glob('*/a.c'):
            path.write_text('broken')
        check(take('second')[0] and not take('first')[0], 'passed: a damaged one is taken')
        good = False
        check(take('bad', 'src/dune2/a.c', anew=True)[0] and take('bad', 'src/dune2/a.c')[0] and
              take('bad', 'src/dune2/a.c')[0], 'passed: one with an error is kept')
    finally:
        builds.SHARED = shared
    print('passed: taken by the next, %d times made again for a reason' % (len(runs) - 1))


def check_older():
    tree = WORK / 'tree'
    source, out = tree / 'src/native/a.c', WORK / 'out'
    source.parent.mkdir(parents=True)
    (tree / 'tools').mkdir()
    source.write_text('1')
    builds.ROOT = tree
    try:
        def build():
            """Whether what was in the folder is still there."""
            done = builds.forget_older(out)
            kept = (out / 'object').is_file()
            (out / 'object').write_text('')
            done()
            return kept
        check(not build() and build(), 'older: an unchanged tree is not left alone')
        now = time.time()
        source.write_text('2')
        os.utime(source, (now + 5, now + 5))
        check(build(), 'older: a later source starts the build anew')
        source.write_text('3')
        os.utime(source, (now - 3600, now - 3600))
        check(not build(), 'older: a source with an earlier time is not noticed')
    finally:
        builds.ROOT = ROOT
    print('older: another source with an earlier time is noticed')


def check_together():
    os.environ.pop('DUNE2_SLOTS', None)     # JOBS is what is counted here, not the places of all checks
    lock, now, most = threading.Lock(), [0], [0]

    def work(number):
        with lock:
            now[0] += 1
            most[0] = max(most[0], now[0])
        print('%d begins' % number)
        time.sleep(.02)
        print('%d ends' % number)
        with lock:
            now[0] -= 1
        return number

    def outer(number):
        return builds.together(*[lambda i=i: work(10 * number + i) for i in range(10)])

    text, before = io.StringIO(), sys.stdout
    with contextlib.redirect_stdout(text):
        sys.stdout = builds.Lines(text)
        results = builds.together(*[lambda n=n: outer(n) for n in range(10)])
    sys.stdout = before
    lines = text.getvalue().splitlines()
    check(results == [[10 * n + i for i in range(10)] for n in range(10)], 'together: the results %s' % results)
    check(most[0] == builds.JOBS, 'together: %d at a time, not %d' % (most[0], builds.JOBS))
    check(len(lines) == 200 and all(a.split()[0] == b.split()[0] for a, b in zip(lines[::2], lines[1::2])),
          'together: what the jobs print is mixed')
    try:
        builds.together(lambda: 1, lambda: sys.exit('no'))
        check(False, 'together: the end of a job is lost')
    except SystemExit as end:
        check(end.code == 'no', 'together: %s' % end)
    print('together: %d at a time, results and lines in their places' % most[0])


def check_xvfb():
    with ThreadPoolExecutor(8) as pool:
        servers = [server for server in pool.map(lambda _: xvfb.start(31234, '800x600'), range(8)) if server]
    for server in servers:
        server.terminate()
        server.wait()
    check(len(servers) == 1, 'xvfb: %d of eight servers have one number' % len(servers))
    print('xvfb: one of eight gets the number')


def main():
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    check_key()
    check_older()
    check_together()
    if xvfb.there():
        check_xvfb()
    else:
        print('NOT RUN: xvfb (no Xvfb)')
    check_passed(builds.SHARED)
    check_kept(builds.SHARED)
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
