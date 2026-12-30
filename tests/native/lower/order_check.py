"""The order of evaluation at the places of the game, read from its code.

  python3 tests/native/lower/order_check.py

1. Borland's listing of every C file (tools/dune2_port_asm.py --build) is
   the code of the original program: every instruction of every listing is
   the next instruction of the loaded DUNE2.EXE, and the lengths add up to
   the modules' sizes. Two listings with a deliberate change (two
   instructions swapped, one left out) must be refused.
2. The table order_sites of src/native/dos/adaptations.json, which holds
   what was read in those listings, is accepted by the translator: every
   entry meets a place of its kind, the hash of its statement holds, and
   where the rules decide they say the same. Four changed tables must be
   refused or change the output: another hash, another kind, the other
   order where the rules decide, the other order where they do not.

3. The same for v1.07: its listings are its program's code, every
   statement of its table has the instructions it has in v1.0, and the
   translator takes the table and leaves no place without an order.

It needs the folders of the whole-program proofs and the listings:
  make listings
(DOSBox and the Borland toolchain; about five minutes). The table itself
is checked by every run of the translator without them.
"""
import copy
import json
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
import dune2_port_asm as asm  # noqa: E402

CONFIG = ROOT / 'src/native/dos/adaptations.json'
OUT = ROOT / 'build/port/ordercheck'
failures = 0


def check(condition, text):
    global failures
    print('%s %s' % ('ok  ' if condition else 'FAIL', text))
    if not condition:
        failures += 1


def lower(config, name, tag):
    """Lowers one file with a configuration; returns (report, output text)."""
    out = OUT / tag
    path = OUT / (tag + '.json')
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(config))
    subprocess.run([sys.executable, str(ROOT / 'tools/dune2_port_lower.py'), '--config', str(path),
                    '--out', str(out), '--source-root', str(ROOT / 'src/dune2'), str(ROOT / 'src/dune2' / name)],
                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    report = json.loads((out / (name + '.json')).read_text()) if (out / (name + '.json')).exists() else {}
    target = out / name
    return report, target.read_text(encoding='latin-1') if target.exists() else ''


def listings():
    if not (asm.LINK / 'DUNE2.MAP').exists() or not asm.OUT.exists():
        check(False, 'the listings are not built (see the head of this file)')
        return
    said = []
    good = asm.check(say=said.append)
    check(len(good) == len(asm.rows()), said[-1])
    for line in said[:-1]:
        print('     ' + line)
    # Rejection: a listing that is not the program's code.
    from capstone import Cs, CS_ARCH_X86, CS_MODE_16
    machine = asm.machine()
    decoder = Cs(CS_ARCH_X86, CS_MODE_16)
    where = asm.modules(machine, asm.LINK / 'DUNE2.MAP')
    found = asm.listing('game/script.c')
    base, size = where[found.segment]
    check(asm.check_listing(machine, decoder, found, base, size)[1] is None, 'script.c: the listing as it is')
    at = next(i for i in range(200, len(found.items) - 1)
              if found.items[i][0] == found.items[i + 1][0] == 'insn' and found.items[i][1] != found.items[i + 1][1]
              and not found.items[i][1].startswith('j') and not found.items[i + 1][1].startswith('j'))
    swapped = copy.copy(found)
    swapped.items = found.items[:at] + [found.items[at + 1], found.items[at]] + found.items[at + 2:]
    check(asm.check_listing(machine, decoder, swapped, base, size)[1] is not None,
          'script.c with two instructions swapped is refused')
    shorter = copy.copy(found)
    shorter.items = found.items[:at] + found.items[at + 1:]
    shorter.procs = {name: index - (index > at) for name, index in found.procs.items()}
    check(asm.check_listing(machine, decoder, shorter, base, size)[1] is not None,
          'script.c with one instruction left out is refused')


def table():
    config = json.loads(CONFIG.read_text())
    entries = config.get('order_sites') or []
    check(len(entries) > 0, 'the table has %d entries' % len(entries))
    report, right = lower(config, 'game/script.c', 'right')
    sites = [s for s in report.get('order_sites', []) if 'compiled code' in s['handled']]
    mine = [e for e in entries if e['file'] == 'game/script.c']
    check(report.get('status') == 'lowered' and len(sites) == len(mine),
          'script.c: %d places take their order from the table of %d entries' % (len(sites), len(mine)))

    def changed(file, line, **new):
        other = copy.deepcopy(config)
        entry = next(e for e in other['order_sites'] if e['file'] == file and e['line'] == line)
        entry.update(new)
        return other

    report, _text = lower(changed('game/script.c', 365, sha256='0' * 64), 'game/script.c', 'hash')
    check(report.get('status') == 'failed' and 'source lines changed' in report.get('error', ''),
          'another hash of the statement is refused')
    report, _text = lower(changed('game/script.c', 365, kind='+'), 'game/script.c', 'kind')
    check(report.get('status') == 'failed' and 'places' in report.get('error', ''),
          'an entry that meets no place of its kind is refused')
    report, _text = lower(changed('ui/widggame.c', 274, order='value'), 'ui/widggame.c', 'rules')
    errors = [f for f in report.get('functions', {}).values() if 'the rules say' in f.get('error', '')]
    check(len(errors) == 1, 'the other order where the rules decide is refused (the rules say target first)')
    report, text = lower(changed('game/script.c', 365, order='value'), 'game/script.c', 'open')
    check(report.get('status') == 'lowered' and text and text != right,
          'the other order where the rules do not decide changes the output')

    # A function that is not translated for another reason (here a helper
    # without its prototype) is reported with that reason, not as an
    # entry of the table that meets no place.
    tree = OUT / 'tree'
    shutil.rmtree(tree, ignore_errors=True)
    (tree / 'tools').mkdir(parents=True)
    for tool in (ROOT / 'tools').glob('dune2_port_*.py'):
        shutil.copy(tool, tree / 'tools')
    shutil.copytree(ROOT / 'src/native/dos/include', tree / 'src/native/dos/include')
    header = tree / 'src/native/dos/include/port_helpers.h'
    lines = header.read_text().split('\n')
    header.write_text('\n'.join(line for line in lines if 'row64_sync' not in line))
    out = tree / 'out'
    done = subprocess.run([sys.executable, str(tree / 'tools/dune2_port_lower.py'), '--config', str(CONFIG),
                           '--out', str(out), '--source-root', str(ROOT / 'src/dune2'),
                           str(ROOT / 'src/dune2/game/mission.c')], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    report = json.loads((out / 'game/mission.c.json').read_text())
    errors = [f.get('error', '') for f in report.get('functions', {}).values() if f['status'] == 'error']
    check(len(lines) > len(header.read_text().split('\n')) and done.returncode != 0
          and report.get('status') == 'errors' and len(errors) == 1 and 'row64_sync is called without' in errors[0]
          and 'order of' not in report.get('error', ''),
          'mission.c without the prototype of row64_sync: the one function is reported with that cause (%s)'
          % '; '.join(errors)[:80])


def version107():
    """v1.07's table is made from v1.0's by the text of the statements
    (tests/native/dos/adaptations_v107.py). Here: v1.07's listings are its
    program's code, and each statement of its table has the instructions
    that the statement has in v1.0, numbers and labels apart; and the
    translator takes the table."""
    old = json.loads(CONFIG.read_text()).get('order_sites') or []
    new = json.loads(CONFIG.with_name('adaptations-v107.json').read_text()).get('order_sites') or []
    before = {}
    for entry in sorted(old, key=lambda e: (e['file'], e['line'])):
        key = (entry['file'], entry['kind'], entry['sha256'], entry['order'])
        before.setdefault(key, []).append(asm.masked(entry['file'], entry['line']))
    asm.select('v107')
    if not (asm.LINK / 'DUNE2.MAP').exists() or not asm.OUT.exists():
        check(False, 'the listings of v1.07 are not built (see the head of this file)')
        return
    said = []
    good = asm.check(say=said.append)
    check(len(good) == len(asm.rows()), 'v1.07: ' + said[-1])
    alike = 0
    seen = {}
    for entry in sorted(new, key=lambda e: (e['file'], e['line'])):
        key = (entry['file'], entry['kind'], entry['sha256'], entry['order'])
        number = seen.get(key, 0)
        seen[key] = number + 1
        if key in before and number < len(before[key]) and asm.masked(entry['file'], entry['line']) == before[key][number]:
            alike += 1
        else:
            print('     %s %d %s: not the instructions of v1.0' % (entry['file'], entry['line'], entry['kind']))
    check(alike == len(new) > 0, 'v1.07: %d of %d statements of its table have the instructions they have in v1.0'
          % (alike, len(new)))
    done = subprocess.run([sys.executable, str(ROOT / 'tools/dune2_port_lower.py'), '--all', '--version', 'v107',
                           '--config', str(CONFIG.with_name('adaptations-v107.json')), '--out', str(OUT / 'v107')],
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    report = json.loads((OUT / 'v107/report.json').read_text())
    sites = [s for f in report['files'] for s in f.get('order_sites', [])]
    left = [s for s in sites if 'not established' in s['handled'] or 'left to the host' in s['handled']]
    taken = [s for s in sites if 'compiled code' in s['handled']]
    check(done.returncode == 0 and len(taken) == len(new) and not left,
          'v1.07: the translator takes %d places from the table of %d entries; %d places without an order'
          % (len(taken), len(new), len(left)))


def main():
    listings()
    table()
    version107()
    print('%d failures' % failures)
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
