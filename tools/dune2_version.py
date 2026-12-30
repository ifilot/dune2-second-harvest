"""The two versions of the original DUNE2.EXE that the checks compare with.

  v100  DUNE2.EXE v1.0, source src/dune2
  v107  DUNE2.EXE v1.07, as the official patch makes it
        (tools/dune2_v107_files.py). src/dune2-v107 holds only the files that
        differ, in the same folders; every other file is taken from src/dune2.

Tools with a choice have the option --version (default v100, or the
environment variable DUNE2_VERSION)."""
import hashlib
import os
from pathlib import Path

import dune2_reference

ROOT = Path(__file__).resolve().parents[1]
DEFAULT = os.environ.get('DUNE2_VERSION', 'v100')


def sha(data):
    return hashlib.sha256(data).hexdigest()


def find(folders, name):
    """The first of the source folders that has the file."""
    for folder in folders:
        if (Path(folder) / name).is_file():
            return Path(folder) / name
    raise SystemExit('no source file %s in %s' % (name, ', '.join(str(f) for f in folders)))


class Version:
    def __init__(self, key, title, pin, reference, variable, sources, stubs, dgroup):
        self.key, self.title, self.pin = key, title, pin
        self.reference, self.variable = ROOT / reference, variable
        self.sources = tuple(ROOT / s for s in sources)         # searched first to last
        self.stubs, self.dgroup = stubs, dgroup                 # image segments: the overlay stubs, first and end; DGROUP

    def reference_path(self, given=None):
        """The EXE to compare with. For v1.0 that is Westwood's file (tools/dune2_reference.py)."""
        path = Path(given or os.environ.get(self.variable) or self.reference)
        return dune2_reference.reference_file(path) if self.key == 'v100' else path

    def read(self, given=None):
        """The bytes of the version's EXE, checked."""
        path = self.reference_path(given)
        if not path.is_file():
            raise SystemExit('no %s: run make original' % path)
        data = path.read_bytes()
        if sha(data) != self.pin:
            raise SystemExit('%s is not DUNE2.EXE %s' % (path, self.title))
        return data

    def source(self, name):
        """The file of a source or header by its path in the source tree: the version's own, else the shared one."""
        return find(self.sources, name)


TABLE = {v.key: v for v in (
    Version('v100', 'v1.0', dune2_reference.ORIGINAL, 'binaries/game-v1.0/DUNE2.EXE', 'DUNE2_REFERENCE',
            ['src/dune2'], (0x3282, 0x332f), 0x332f),
    Version('v107', 'v1.07', '219e2b2f18f8563cf44a47f7bbcd8a3d4c671cd901d54e500c68ab44d0169546',
            'build/dune2/v107-files/game/DUNE2.EXE', 'DUNE2_REFERENCE_V107',
            ['src/dune2-v107', 'src/dune2'], (0x3231, 0x32f0), 0x32f0),
)}


def get(key):
    if key not in TABLE:
        raise SystemExit('unknown version %s; one of %s' % (key, ' '.join(TABLE)))
    return TABLE[key]


def argument(parser, default=None):
    parser.add_argument('--version', default=default or DEFAULT, choices=sorted(TABLE), help='version of the game (default %(default)s)')
