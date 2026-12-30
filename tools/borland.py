"""What both build tools share: the Borland tools, DOSBox and checksums."""
import argparse
import hashlib
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLCHAIN_SUMS = ROOT / 'tools/toolchain.sha256'
CHECKSUMS = ROOT / 'checksums.sha256'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def sums(path):
    """{file name: SHA-256} of a file in the format of sha256sum."""
    lines = (line.split(maxsplit=1) for line in path.read_text().splitlines() if line.strip())
    return {name.strip(): digest for digest, name in lines}


def arguments(description):
    parser = argparse.ArgumentParser(description=description, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--toolchain', type=Path, default=os.environ.get('DOS_TOOLCHAIN') or ROOT / 'toolchain',
                        help='folder that holds BC/ (default: $DOS_TOOLCHAIN, else toolchain/)')
    parser.add_argument('--dosbox', default=os.environ.get('DOSBOX') or 'dosbox',
                        help='the emulator (default: $DOSBOX, else dosbox)')
    parser.add_argument('--work', type=Path, metavar='DIR',
                        help='new folder for the intermediate files, which are then kept '
                             '(default: a temporary folder, kept only when the build fails)')
    return parser


def check_toolchain(folder):
    """Refuse other tools than Borland C++ 3.1: they make other bytes."""
    folder = Path(folder).resolve()
    wrong = []
    for name, digest in sums(TOOLCHAIN_SUMS).items():
        path = folder / name
        if not path.is_file():
            wrong.append('missing   ' + name)
        elif sha(path.read_bytes()) != digest:
            wrong.append('different ' + name)
    if wrong:
        raise SystemExit('%s does not hold the Borland C++ 3.1 this build needs (see README.md):\n  %s' % (
            folder, '\n  '.join(wrong)))
    return folder


class Work:
    """The folder that DOS sees as D:. A temporary one is removed when the build succeeds."""

    def __init__(self, given):
        self.keep = given is not None
        if given:
            given.mkdir(parents=True)
            self.path = given.resolve()
        else:
            self.path = Path(tempfile.mkdtemp(prefix='dune2-build-'))

    def __enter__(self):
        return self.path

    def __exit__(self, kind, value, trace):
        if self.keep or kind:
            print('intermediate files: %s' % self.path)
        else:
            shutil.rmtree(self.path)


def run_dos(work, toolchain, dosbox, batch, lines, cycles, timeout=900):
    """Run the lines as a batch file on D: (the work folder), with the Borland tools on C:."""
    name = Path(batch).stem
    (work / batch).write_text('\r\n'.join(['@echo off', r'path C:\BC\BIN', 'D:'] + lines + ['exit', '']), newline='')
    (work / (name + '.conf')).write_text(
        '[sdl]\nfullscreen=false\noutput=surface\n[dosbox]\nmemsize=16\n'
        '[cpu]\ncore=normal\ncputype=386\ncycles=%s\n[mixer]\nnosound=true\n' % cycles)
    command = [dosbox, '-conf', str(work / (name + '.conf')), '-c', 'mount c "%s"' % toolchain,
               '-c', 'mount d "%s"' % work, '-c', 'D:', '-c', batch, '-c', 'exit']
    try:
        done = subprocess.run(command, env=dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy'),
                              stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
    except FileNotFoundError:
        raise SystemExit('DOSBox not found: %s (set DOSBOX or --dosbox)' % dosbox)
    (work / (name + '.LOG')).write_bytes(done.stdout)


def deliver(work, files, target, expected):
    """Copy the results to build/TARGET and check the EXE, the first of the files. None: nothing to check."""
    out = ROOT / 'build' / target
    out.mkdir(parents=True, exist_ok=True)
    for name in files:
        shutil.copyfile(work / name, out / name)
    exe = out / files[0]
    data = exe.read_bytes()
    shown = exe.relative_to(ROOT)
    print('%s: %d bytes, sha256 %s' % (shown, len(data), sha(data)))
    if expected is None:
        print('NOT CHECKED: a variant, not the original program')
        return
    if sha(data) != expected:
        raise SystemExit('DIFFERENT: %s should have sha256 %s' % (shown, expected))
    print('IDENTICAL to the original %s' % shown.as_posix().split('/', 1)[1])
