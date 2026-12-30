"""What several checks build alike, made once: the translated C of each version
and the programs of it. And cases side by side.

  translated(version)          folder of the C that src/native/dos/translate.py
                               makes of v100 or v107
  launcher(name, *options)     folder of a build of src/native with the target
                               dune2, for cmake's further options; targets=
                               names others, such as those of BACKDROP_CHECKS
  alone(version)               the program of src/native/dos of one version
  together(*jobs)    [result] of functions that depend on nothing of
                               each other, at most JOBS at a time

They lie in build/dune2/shared (DUNE2_SHARED names another folder) and stay
there for the next check and the next run. A translation is found by the digest
of everything it is made from, translator included, and its own files must have
the digest written down when it was made; otherwise it is made anew. In the
folder of a build cmake and ninja run every time, as in any build by hand, and
do what has changed. original_data_check.py takes nothing from here: it builds
from a copy of the tracked files in an empty folder."""
import contextlib
import fcntl
import hashlib
import json
import os
import shutil
import subprocess
import sys
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import slots

ROOT = Path(__file__).resolve().parents[3]
SHARED = Path(os.environ.get('DUNE2_SHARED', ROOT / 'build/dune2/shared'))
JOBS = min(6, os.cpu_count() or 1)
KEPT = 6                        # translations of older sources that stay
CONFIG = {'v100': 'src/native/dos/adaptations.json', 'v107': 'src/native/dos/adaptations-v107.json'}


@contextlib.contextmanager
def locked(name):
    """One process at a time; the system opens the lock of one that has ended."""
    SHARED.mkdir(parents=True, exist_ok=True)
    with open(SHARED / (name + '.lock'), 'w') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        yield


# ---- Translations ----

def digest(folder, *files):
    total = hashlib.sha256()
    for path in sorted(p for p in folder.rglob('*') if p.is_file()) + sorted(files):
        total.update(('%s\n' % path.relative_to(folder if path.is_relative_to(folder) else ROOT)).encode())
        total.update(hashlib.sha256(path.read_bytes()).digest())
    return total.hexdigest()


def key(version):
    """Of all that translate.py reads, and of the programs it runs."""
    import pycparser
    total = hashlib.sha256()
    folders = ['src/dune2', 'src/native/dos/include'] + ['src/dune2-v107'] * (version == 'v107')
    for folder in folders:
        total.update(digest(ROOT / folder).encode())
    for path in [ROOT / CONFIG[version], ROOT / 'src/native/dos/translate.py', *sorted((ROOT / 'tools').glob('dune2_port_*.py'))]:
        total.update(('%s %s\n' % (path.name, hashlib.sha256(path.read_bytes()).hexdigest())).encode())
    gcc = subprocess.run(['gcc', '--version'], capture_output=True, text=True, check=True).stdout
    total.update(repr((version, sys.version, pycparser.__version__, gcc, os.environ.get('DUNE2_LOWER_BOUNDS'))).encode())
    return total.hexdigest()


def translated(version):
    name = '%s-%s' % (version, key(version)[:20])
    folder, made = SHARED / 'translated' / name, SHARED / 'translated' / (name + '.txt')
    with locked('translated-' + version):
        if folder.is_dir() and made.is_file() and made.read_text() == digest(folder):
            os.utime(made)
            return folder
        folder.parent.mkdir(exist_ok=True)
        made.unlink(missing_ok=True)
        shutil.rmtree(folder, ignore_errors=True)
        done = subprocess.run([sys.executable, ROOT / 'src/native/dos/translate.py', version, folder], capture_output=True,
                              text=True)
        if done.returncode:
            sys.exit('FAIL: the translation of %s\n%s' % (version, (done.stdout + done.stderr)[-3000:]))
        made.write_text(digest(folder))
        old = sorted(folder.parent.glob(version + '-*.txt'), key=lambda p: p.stat().st_mtime)[:-KEPT]
        for path in old:
            shutil.rmtree(path.with_suffix(''), ignore_errors=True)
            path.unlink()
    return folder


def report(folder):
    """The translator's counts."""
    return json.loads((folder / 'report.json').read_text())['total']


# ---- Programs ----

def forget_older(out):
    """ninja goes by times. A source that was put in place of another with a time
    before the last build (cp -p, an unpacked archive) would not be compiled, so
    then the folder of the build goes."""
    seen = {str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest()
            for folder in ('src/native', 'tools') for p in sorted((ROOT / folder).rglob('*')) if p.is_file()}
    list_of = out / 'sources.json'
    if list_of.is_file():
        built, before = list_of.stat().st_mtime, json.loads(list_of.read_text())
        if any(before.get(name) != value and (ROOT / name).stat().st_mtime <= built for name, value in seen.items()):
            shutil.rmtree(out)
    out.mkdir(exist_ok=True)
    return lambda: list_of.write_text(json.dumps(seen))


def build(name, source, *options, targets=('dune2',)):
    out = SHARED / name
    # With ccache a file compiled in one of these folders serves the others too:
    # paths are taken relative to the build and not written into the key.
    environment = dict(os.environ)
    environment.setdefault('CCACHE_BASEDIR', str(ROOT))
    environment.setdefault('CCACHE_NOHASHDIR', '1')
    with locked(name):
        built = forget_older(out)
        for words in (['cmake', '-S', ROOT / source, '-B', out, '-G', 'Ninja', *options],
                      ['cmake', '--build', out, '--target', *targets]):
            done = subprocess.run(list(map(str, words)), capture_output=True, text=True, errors='replace', env=environment)
            if done.returncode:
                sys.exit('FAIL: %s does not build\n%s' % (name, (done.stdout + done.stderr)[-3000:]))
        built()
    return out


def launcher(name='launcher', *options, targets=('dune2',)):
    one, other = together(lambda: translated('v100'), lambda: translated('v107'))
    return build(name, 'src/native', '-DBUILD_TESTING=OFF', '-DBACKDROP_CHECKS=ON', '-DCLASSIC100_TRANSLATED=%s' % one,
                 '-DCLASSIC107_TRANSLATED=%s' % other, *options, targets=targets)


def alone(version):
    return build('alone-' + version, 'src/native/dos', '-DSANITIZE=OFF', '-DDUNE2_TRANSLATED=%s' % translated(version),
                 '-DDUNE2_LOWER_INCLUDE=%s' % (ROOT / 'src/native/dos/include'),
                 '-DDUNE2_V107=%s' % ('ON' if version == 'v107' else 'OFF')) / 'dune2'


# ---- Side by side ----

class Lines:
    """What a job prints comes when it has ended, in one piece."""

    def __init__(self, stream):
        self.stream, self.of = stream, threading.local()

    def write(self, text):
        kept = getattr(self.of, 'text', None)
        return self.stream.write(text) if kept is None else kept.append(text)

    def flush(self):
        self.stream.flush()


SLOTS = threading.Semaphore(JOBS)


class Place:
    """One of JOBS here, and one of the places of all checks (slots.py)."""

    def take(self):
        SLOTS.acquire()
        self.held = slots.one()
        self.held.__enter__()

    def give(self):
        self.held.__exit__(None, None, None)
        SLOTS.release()


def together(*jobs):
    if not isinstance(sys.stdout, Lines):
        sys.stdout = Lines(sys.stdout)
    out, turn = sys.stdout, threading.Lock()

    def run(job):
        out.of.place = Place()
        out.of.place.take()
        out.of.text = []
        try:
            return job()
        finally:
            text, out.of.text = ''.join(out.of.text), None
            with turn:
                out.write(text)
                out.flush()
            out.of.place.give()

    # A job that has jobs of its own gives its place away while it waits for them.
    nested = getattr(out.of, 'text', None)
    if nested is not None:
        out.of.place.give()
    try:
        with ThreadPoolExecutor(max(1, len(jobs))) as pool:
            futures = [pool.submit(run, job) for job in jobs]
    finally:
        if nested is not None:
            out.of.place.take()
    return [future.result() for future in futures]
