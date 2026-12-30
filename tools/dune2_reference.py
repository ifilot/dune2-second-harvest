"""The reference: DUNE2.EXE v1.0 as Westwood built it.

  python3 tools/dune2_reference.py             make it and print its path
  python3 tools/dune2_reference.py --self-test

The DUNE2.EXE of the tracked archive is not quite that file. After the
program was built one byte was changed, at file offset 4DF5Bh: EBh, a
jump that is always taken, for 74h, a jump taken when the answer is right.
It makes the program approve every answer to the question about the
manual. Westwood's own patch to v1.07 refuses the changed file and accepts
the file with 74h.

The tools compare with Westwood's file. The supplied file in binaries/ is
never written to: a copy with the byte put back is kept at
build/dune2/reference/DUNE2.EXE. An option --reference and the variable
DUNE2_REFERENCE may name either file; any other file is passed on as it
is, and the tools refuse it by its SHA256.
"""
import hashlib
import os
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SUPPLIED = 'd49f45729babd298fd72d0f623cc3cfaa4c3d144ab38e53f24355f2208b4e5a0'
ORIGINAL = '1719d55103a6171626b58fa6c7d10cf821bdcf714e04ad9ae628bc8d8167ef38'
PLACE, CHANGED, WESTWOOD = 0x4df5b, 0xeb, 0x74
RESTORED = ROOT / 'build/dune2/reference/DUNE2.EXE'
# A string, so that argparse passes it through reference_file.
DEFAULT = os.environ.get('DUNE2_REFERENCE') or str(ROOT / 'binaries/game-v1.0/DUNE2.EXE')


def sha(data):
    return hashlib.sha256(data).hexdigest()


def restore(data):
    """Westwood's file from the supplied one; any other data unchanged."""
    if sha(data) != SUPPLIED:
        return data
    if data[PLACE] != CHANGED:
        raise ValueError('byte %Xh of the supplied file is not %02Xh' % (PLACE, CHANGED))
    data = data[:PLACE] + bytes([WESTWOOD]) + data[PLACE + 1:]
    if sha(data) != ORIGINAL:
        raise ValueError('the restored file is not the one that the patch to v1.07 accepts')
    return data


def reference_file(path):
    """The path to use for `path`: the restored copy when it is the supplied file."""
    path = Path(path)
    if not path.is_file():
        return path
    data = path.read_bytes()
    if sha(data) != SUPPLIED:
        return path
    if not RESTORED.is_file() or sha(RESTORED.read_bytes()) != ORIGINAL:
        RESTORED.parent.mkdir(parents=True, exist_ok=True)
        handle, name = tempfile.mkstemp(dir=RESTORED.parent)
        with os.fdopen(handle, 'wb') as file:
            file.write(restore(data))
        os.replace(name, RESTORED)      # tools that start together may both do this
    return RESTORED


def self_test():
    data = reference_file(DEFAULT).read_bytes()
    if sha(data) != ORIGINAL:
        raise SystemExit('FAIL: %s is not DUNE2.EXE v1.0 (sha256 %s)' % (DEFAULT, sha(data)[:16]))
    supplied = data[:PLACE] + bytes([CHANGED]) + data[PLACE + 1:]
    other = bytes([data[0] ^ 1]) + supplied[1:]
    checks = [('the supplied file gives Westwood\'s', restore(supplied) == data),
              ('Westwood\'s file stays as it is', restore(data) == data),
              ('a file with another byte changed is not restored', restore(other) == other)]
    for text, passed in checks:
        print('%s  %s' % ('PASS' if passed else 'FAIL', text))
    raise SystemExit(0 if all(passed for _, passed in checks) else 1)


if __name__ == '__main__':
    if sys.argv[1:] == ['--self-test']:
        self_test()
    if sys.argv[1:]:
        raise SystemExit(__doc__)
    path = reference_file(DEFAULT)
    if not path.is_file() or sha(path.read_bytes()) != ORIGINAL:
        raise SystemExit('%s is not DUNE2.EXE v1.0; make original extracts it' % DEFAULT)
    print(path)
