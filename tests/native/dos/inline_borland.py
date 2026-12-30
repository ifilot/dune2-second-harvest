"""Shared by the *_inline_check.py files whose replacement is plain C: the
original lines of the source and the replacement text are compiled into two
functions by Borland C++ and run over the same inputs."""
import json
import os
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests/native/rtl'))
from regenerate import borland  # noqa: E402

TABLE = ROOT / 'src/native/dos/adaptations.json'


def lines(source, first, last):
    """Lines first..last of src/dune2/source, as they are."""
    text = (ROOT / 'src/dune2' / source).read_text(encoding='latin1').split('\n')
    return '\n'.join(text[first - 1:last]) + '\n'


def in_table(*texts):
    """The build must use exactly the text that is compared."""
    used = [entry['replacement'] for entry in json.loads(TABLE.read_text())['adaptations']]
    used = ['\n'.join(text) if isinstance(text, list) else text for text in used]
    for text in texts:
        if not any(('\n' + text.strip('\n') + '\n') in '\n' + entry.strip('\n') + '\n' for entry in used):
            sys.exit('FAIL: not in %s:\n%s' % (TABLE.name, text))


def compare(site, program, original, replacement, mutated, options, headers=()):
    """program: a C file with @BODY@ where the lines go; it prints one line a
    case.  The mutated replacement must give other output."""
    out = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/rtl/inline')) / re.sub(r'\W', '_', site)
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    for header in headers:
        shutil.copy(ROOT / 'src/dune2/include' / header, out / header.upper())
    bodies = {'ORIG': original, 'NEW': replacement, 'MUT': mutated}
    results = borland(out, {name: (program.replace('@BODY@', body), options)
                            for name, body in bodies.items()})
    cases = results['ORIG'].count(b'\n')
    same = cases > 0 and results['ORIG'] == results['NEW']
    rejected = results['ORIG'] != results['MUT']
    print('%s: %d cases, %s; mutated replacement %s' %
          (site, cases, 'identical' if same else 'DIFFERENT, FAIL',
           'rejected' if rejected else 'NOT DETECTED, FAIL'))
    return same and rejected
