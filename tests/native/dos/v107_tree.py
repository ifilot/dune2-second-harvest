"""The source of v1.07 as one folder, and the translator run over it.

src/dune2-v107 holds the files that differ from src/dune2; the build of v1.07
takes its own file where there is one. compose() writes that folder. The
translator has --version v107, which searches both folders, but a header of
src/dune2 that includes another finds its neighbour there first, so that
v1.0's gui.h is read for v1.07 (the preprocessor looks next to the including
file). One composed folder avoids it.
"""
import json
import shutil
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import adaptations_check as adaptations  # noqa: E402
from adaptations_check import ROOT, run  # noqa: E402

CONFIG = ROOT / 'src/native/dos/adaptations-v107.json'
# Files of v1.0 with no code in v1.07.
GONE = ('game/scensave.c',)


def compose(folder):
    folder = Path(folder)
    shutil.rmtree(folder, ignore_errors=True)
    shutil.copytree(ROOT / 'src/dune2', folder)
    shutil.copytree(ROOT / 'src/dune2-v107', folder, dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns('static', 'link'))
    for name in GONE:
        (folder / name).unlink()
    return folder


def prepare(source):
    """A copy of the translator whose src/dune2 is the folder of v1.07; its
    output is tree/build/port/v100."""
    tree = adaptations.prepare(source)          # WORK/tree, with the prototypes of the helpers
    (tree / 'src/dune2').unlink()
    compose(tree / 'src/dune2')
    return tree


def translate(tree, config=CONFIG, anew=False):
    """(exit status, the report's totals, text). One without an error is kept
    for the next check that asks for the same (adaptations_check.keep)."""
    report = tree / 'build/port/v100/report.json'
    result = [0, 'as translated before']

    def make():
        done = run(sys.executable, 'tools/dune2_port_lower.py', '--all', '--compile', '--config', config, cwd=tree)
        if not report.is_file():
            sys.exit('FAIL: the translator did not run\n' + done.stdout + done.stderr)
        result[:] = done.returncode, done.stdout + done.stderr
        total = json.loads(report.read_text())['total']
        return not any([done.returncode, total['errors'], total['failed'], total['compile_failed'],
                        total['functions_error']])
    adaptations.keep(tree, 'checked-v107', [config, __file__], make, anew)
    return result[0], json.loads(report.read_text())['total'], result[1]
