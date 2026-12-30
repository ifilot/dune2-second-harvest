#!/usr/bin/env python3
"""The translated C of one version, for engines.cmake.

  python3 src/native/dos/translate.py v100|v107 OUT

Runs tools/dune2_port_lower.py over one folder that holds the source of the
version. For v1.07 that is src/dune2 with the files of src/dune2-v107 in
place of those that differ, as tests/native/dos/v107_tree.py makes it: with
the two folders searched one behind the other, a header of src/dune2 that
includes another would find the one of v1.0 beside it."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
# Without code in v1.07.
GONE = ('game/scensave.c',)


def main():
    version, out = sys.argv[1], Path(sys.argv[2]).resolve()
    config = ROOT / ('src/native/dos/adaptations%s.json' % {'v100': '', 'v107': '-v107'}[version])
    with tempfile.TemporaryDirectory(prefix='dune2-translate-') as tree:
        tree = Path(tree)
        (tree / 'tools').mkdir()
        for tool in (ROOT / 'tools').glob('dune2_port_*.py'):
            shutil.copy(tool, tree / 'tools')
        shutil.copytree(ROOT / 'src/native/dos/include', tree / 'src/native/dos/include')
        shutil.copytree(ROOT / 'src/dune2', tree / 'src/dune2')
        if version == 'v107':
            shutil.copytree(ROOT / 'src/dune2-v107', tree / 'src/dune2', dirs_exist_ok=True,
                            ignore=shutil.ignore_patterns('static', 'link'))
            for name in GONE:
                (tree / 'src/dune2' / name).unlink()
        done = subprocess.run([sys.executable, 'tools/dune2_port_lower.py', '--all', '--config', config], cwd=tree,
                              capture_output=True, text=True)
        made = tree / 'build/port/v100'
        if done.returncode or not (made / 'report.json').is_file():
            sys.exit(done.stdout + done.stderr)
        shutil.rmtree(out, ignore_errors=True)
        shutil.move(made, out)


if __name__ == '__main__':
    main()
