"""Work side by side without more of it than the machine has processors.

  one()               a place to work in, for a with statement: as many as
                      run_all.py gives out, over all checks together
  placed(job, ...)    a call in such a place, for pools of threads
  each(jobs, most)    [result] of calls (function, *arguments), each in a
                      process of its own; what they print comes in their order
  AT_ONCE             how many parts of its work a check should start at a time

run_all.py starts a check in a place and names the folder of all places in
DUNE2_SLOTS. That place is for the check itself or, while it waits for its
parts, for one of them; every other part takes a further one. So a check never
waits for all others, and none that ends, however it ends, keeps a place: a
place is a locked file, and the system opens the lock of a process that is
gone. Without DUNE2_SLOTS (a check run by hand) one() does not wait.

A part in each() begins as a copy of the program at that moment and shares
nothing with the others afterwards. Its result must be something pickle can
write. A part that raises or exits has failed: the others still run, all
output is printed, and then the program ends with a message."""
import atexit
import contextlib
import fcntl
import os
import pickle
import random
import select
import sys
import tempfile
import time
import traceback

AT_ONCE = max(2, (os.cpu_count() or 1) - 2)
_own = []                       # (process, path): the place that this check was started in


def own():
    """Made by the first that asks: before the first fork, so that all parts have the same."""
    if not _own:
        file, path = tempfile.mkstemp(prefix='place-')
        os.close(file)
        _own.append(path)
        maker = os.getpid()
        atexit.register(lambda: os.getpid() == maker and os.path.exists(path) and os.unlink(path))
    return _own[0]


def lock(path):
    """The locked file, or None when another has it."""
    file = os.open(path, os.O_RDWR | os.O_CLOEXEC)
    try:
        fcntl.flock(file, fcntl.LOCK_EX | fcntl.LOCK_NB)
        return file
    except BlockingIOError:
        os.close(file)
        return None


def free(folder):
    """How many places are free at this moment."""
    files = [lock(os.path.join(folder, name)) for name in os.listdir(folder)]
    found = [file for file in files if file is not None]
    for file in found:
        os.close(file)
    return len(found)


def take(folder, first=None):
    """Wait for a place of the folder, or for `first`; closing the file gives it back."""
    names = [os.path.join(folder, name) for name in os.listdir(folder)]
    pause = .01
    while True:
        random.shuffle(names)
        for path in ([first] if first else []) + names:
            file = lock(path)
            if file is not None:
                return file
        time.sleep(pause * random.uniform(.5, 1))
        pause = min(.03, 1.5 * pause)


@contextlib.contextmanager
def one():
    folder = os.environ.get('DUNE2_SLOTS')
    file = take(folder, own()) if folder else None
    try:
        yield
    finally:
        if file is not None:
            os.close(file)


def placed(function, *arguments):
    """For a pool of threads whose jobs wait for programs: the job in a place."""
    with one():
        return function(*arguments)


def _part(job, output, answer):
    """In the new process."""
    code = 1
    try:
        os.dup2(output.fileno(), 1)
        os.dup2(output.fileno(), 2)
        sys.stdout = open(1, 'w', closefd=False)
        sys.stderr = open(2, 'w', closefd=False)
        with one():
            result = job[0](*job[1:])
        pickle.dump(result, answer)
        answer.flush()
        code = 0
    except SystemExit as end:
        if end.code is None or end.code == 0:
            print('a part must return, not exit')
        elif not isinstance(end.code, int):
            print(end.code)
    except BaseException:
        traceback.print_exc()
    finally:
        with contextlib.suppress(Exception):
            sys.stdout.flush()
            sys.stderr.flush()
        os._exit(code)          # what the copy would do at its end is the first program's to do


def each(jobs, most=None):
    jobs, most = list(jobs), most or AT_ONCE
    own()
    sys.stdout.flush()
    sys.stderr.flush()
    kept, running, ended, shown = [], {}, {}, 0
    while shown < len(jobs):
        while len(kept) < len(jobs) and len(running) < most:
            output, answer = tempfile.TemporaryFile(), tempfile.TemporaryFile()
            child = os.fork()
            if not child:
                _part(jobs[len(kept)], output, answer)
            running[os.pidfd_open(child)] = child, len(kept)
            kept.append((output, answer))
        for file in select.select(list(running), [], [])[0]:
            child, number = running.pop(file)
            os.close(file)
            ended[number] = os.waitstatus_to_exitcode(os.waitpid(child, 0)[1])
        while shown in ended:   # in their order, as soon as all before them have ended
            output = kept[shown][0]
            output.seek(0)
            sys.stdout.write(output.read().decode(errors='replace'))
            if ended[shown] < 0:
                print('a part was ended by signal %d' % -ended[shown])
            sys.stdout.flush()
            shown += 1
    failed = [number for number in range(len(jobs)) if ended[number]]
    if failed:
        raise SystemExit('FAILED: %d of %d parts: %s' % (len(failed), len(jobs), ', '.join(
            '%s%r' % (jobs[n][0].__name__, tuple(jobs[n][1:])) for n in failed)[:500]))
    results = []
    for _, answer in kept:
        answer.seek(0)
        results.append(pickle.load(answer))
    return results
