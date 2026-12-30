#!/usr/bin/env python3
"""Run a function of the game twice, as the original machine code and as the
translated C, from one state with one set of arguments, and compare the result
and every byte both sides have.

  python3 tests/native/dos/function_diff.py [--build] [-n CASES] [name ...]

The functions and their arguments are the table in function_diff_table.py.
The report goes to build/dune2/port-diff/report.txt.
"""
import argparse
import ctypes
import json
import os
import random
import re
import signal
import struct
import sys
import time
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import function_diff_core as core  # noqa: E402
import slots  # noqa: E402
import function_diff_world as world  # noqa: E402
from function_diff_table import TABLE, TABLE_SCREEN  # noqa: E402

BUDGET = 8              # seconds of cases for one function; None: every case
ALARM = 5               # seconds for one case on the host side
CRASHES = 6
EDGES = (0, 1, 2, 3, 4, 7, 8, 15, 16, 31, 63, 64, 65, 101, 102, 127, 128, 255, 256, 257,
         0x7fff, 0x8000, 0x8001, 0xfffe, 0xffff)


def value(token, size, signed, rng):
    """One argument of a generator token."""
    if token == 'i':
        pick = rng.random()
        if pick < 0.35:
            v = rng.choice(EDGES)
        elif pick < 0.65:
            v = rng.randrange(0, 40)
        else:
            v = rng.getrandbits(8 * size)
        v &= (1 << 8 * size) - 1
        return v - (1 << 8 * size) if signed and v >> (8 * size - 1) else v
    if token in world.VALUES:
        return world.VALUES[token](rng)
    if '..' in token:
        low, high = token.split('..')
        return rng.randint(int(low, 0), int(high, 0))
    if '|' in token:
        return int(rng.choice(token.split('|')), 0)
    return int(token, 0)


def arguments(sides, name, tokens, rng):
    types = sides.functions[name]['arguments']
    tokens = [t for t in tokens if t[0] not in '@^!']
    if tokens and len(tokens) != len(types):
        raise ValueError('%s takes %d arguments' % (name, len(types)))
    out = []
    sides.strings = 0
    for n, t in enumerate(types):
        token = tokens[n] if tokens else 'i'
        if t[0] == 'p' or token.startswith('&'):
            out.append(world.pointer(sides, token, rng))
        else:
            out.append(value(token, sides.types.dos_size(t), t[0] == 'i' and t[2], rng))
    return out


def globals_first(sides, tokens, rng):
    """The tokens @global=generator and @global.field=generator of a row."""
    for token in tokens:
        if not token.startswith('@'):
            continue
        target, generator = token[1:].split('=')
        if generator.startswith('&'):
            sides.point(target, *world.pointer(sides, generator, rng)[1:])
            continue
        variable, _, field = target.partition('.')
        t, at = sides.variables[variable], 0
        if field:
            at, t = sides.types.field(t, field)
        size = sides.types.dos_size(t)
        sides.set_int(variable, value(generator, size, False, rng), size, at)


LIMIT = 3_000_000          # DOS instructions of a case; --screen needs more


def trial(sides, name, tokens, seed):
    """One case: None, or what differs; then the outcome, to count the distinct
    ones."""
    rng = random.Random(seed)
    sides.reset()
    values = arguments(sides, name, tokens, rng)
    globals_first(sides, tokens, rng)
    sides.mark()
    for token in tokens:
        if token.startswith('!'):       # here: the state in front of the call is made without the change
            ctypes.c_int.in_dll(sides.lib, 'planted_change').value = int(token[1:])
    dos, host = sides.call(name, values, limit=LIMIT)
    differences, changed = sides.differences()
    if dos != host:
        differences.insert(0, ('result', dos, host))
    if sides.calls[0] != sides.calls[1]:
        differences.insert(0, ('calls', sides.calls[0][:3], sides.calls[1][:3]))
    outcome = (repr(dos), tuple(sides.dos_bytes(d, s) for n, _, d, s, _, _ in sides._items() if n in changed))
    if differences:
        return {'arguments': repr(values), 'differences': repr(differences[:4])}, outcome
    return None, outcome


def function(sides, name, tokens, cases, worlds, record, report, end):
    """The cases of one function from record['next'] to `end`. Runs in a child
    process; report(record) is called in front of each case, so that the parent
    knows how far it came if the host side does not return."""
    stopped_in_a_row = 0
    start = time.time()
    share = -(-cases // len(worlds))
    world_now = None
    for case in range(record['next'], end):
        if case // share != world_now:
            world_now = case // share
            sides.restore(worlds[world_now])
        if BUDGET and time.time() - start > BUDGET:
            record['cut'] = end - case        # not run; report() says how many
            break
        record['next'] = case
        report(record)
        signal.alarm(ALARM)
        try:
            difference, outcome = trial(sides, name, tokens, '%s/%d' % (name, case))
        except core.DosStop as error:
            signal.alarm(0)
            key = str(error)[:90]
            record['stopped'][key] = record['stopped'].get(key, 0) + 1
            stopped_in_a_row += 1
            if stopped_in_a_row >= 40 and not record['cases']:
                break
            continue
        signal.alarm(0)
        stopped_in_a_row = 0
        record['cases'] += 1
        outcome = zlib.crc32(repr(outcome).encode())
        if outcome not in record['outcomes']:
            record['outcomes'].append(outcome)
        if difference:
            record['different'] += 1
            record['first'] = record['first'] or dict(difference, case=case)
        else:
            record['equal'] += 1
    record['next'] = end
    report(record)


def child(sides, name, tokens, cases, worlds, record, end):
    """function() in a forked process; (the last record it reported, the signal
    that ended it or None)."""
    read, write = os.pipe()
    pid = os.fork()
    if not pid:
        os.close(read)
        ctypes.CDLL(None).prctl(4, 0)       # PR_SET_DUMPABLE: no core file

        def report(state):
            os.write(write, (json.dumps(state) + '\n').encode())

        try:
            function(sides, name, tokens, cases, worlds, record, report, end)
        except BaseException as error:  # noqa: BLE001
            report(dict(record, next=end, error='%s: %s' % (type(error).__name__, error)))
        os._exit(0)
    os.close(write)
    with os.fdopen(read, 'rb') as stream:
        lines = stream.read().split(b'\n')
    _, status = os.waitpid(pid, 0)
    if len(lines) > 1:
        record = json.loads(lines[-2])
    return record, signal.Signals(os.WTERMSIG(status)).name if os.WIFSIGNALED(status) else None


def forked(sides, name, tokens, cases, worlds, first=0, end=None):
    """The record of one function, or of its cases from `first` to `end`: a new
    child behind every case in which the host side died, CRASHES times at most."""
    end = cases if end is None else end
    record = {'next': first, 'cases': 0, 'equal': 0, 'different': 0, 'stopped': {}, 'outcomes': [], 'first': None,
              'crashes': 0, 'crash': None}
    while record['next'] < end:
        record, died = child(sides, name, tokens, cases, worlds, record, end)
        if not died:
            break
        record['crashes'] += 1
        if not record['crash']:
            try:
                values = arguments(sides, name, tokens, random.Random('%s/%d' % (name, record['next'])))
            except (AttributeError, ValueError):    # a token that only the trial of another check knows
                values = tokens
            record['crash'] = {'case': record['next'], 'signal': died, 'arguments': repr(values)}
        if record['crashes'] >= CRASHES:
            break
        record['next'] += 1
    return record


def joined(records):
    """One record of those of the parts of a function, in the order of the cases."""
    out = dict(records[-1], stopped={}, outcomes=[])
    for key in ('cases', 'equal', 'different', 'crashes', 'cut'):
        if any(key in record for record in records):
            out[key] = sum(record.get(key, 0) for record in records)
    for key in ('first', 'crash', 'error'):
        given = [record[key] for record in records if record.get(key)]
        if given:
            out[key] = given[0]
    for record in records:
        for key, count in record['stopped'].items():
            out['stopped'][key] = out['stopped'].get(key, 0) + count
        out['outcomes'] += [outcome for outcome in record['outcomes'] if outcome not in out['outcomes']]
    out['distinct'] = len(out.pop('outcomes'))
    return out


def verdict(record):
    if record.get('different'):
        return 'DIFFERENT'
    if record.get('error') or record.get('crashes'):
        return 'ERROR'
    if not record.get('cases'):
        return 'NOT RUN'
    return 'equal'


def line(name, record, where):
    text = '%-32s %-9s %5d cases %5d equal %4d outcomes' % (
        name, verdict(record), record.get('cases', 0), record.get('equal', 0), record.get('distinct', 0))
    if record.get('cut'):
        text += '  [%d cases not run: time]' % record['cut']
    if record.get('stopped'):
        text += '  [DOS side stopped: %s]' % '; '.join('%dx %s' % (v, k) for k, v in
                                                       sorted(record['stopped'].items(), key=lambda x: -x[1])[:2])
    if record.get('error'):
        text += '  ' + record['error'][:200]
    at = '%s:%s' % (where['file'].split('/port-diff/')[-1], where['line'])
    if record.get('crash'):
        text += '\n    %s host side died %d times, first %s in case %d arguments %s' % (
            at, record['crashes'], record['crash']['signal'], record['crash']['case'], record['crash']['arguments'])
    if record.get('first'):
        text += '\n    %s case %d arguments %s\n    %s' % (
            at, record['first']['case'], record['first']['arguments'], record['first']['differences'])
    return text


# Differences found and not yet corrected in the port, each (file, old text of
# the translation, new text, function). --repair and the check apply them, so
# that the rest of each function is still compared. None now: what was found is
# adaptation S1 (map_area) and D3 (house_get).
REPAIRS = ()


class Missing(Exception):
    pass


def variant(name, edits):
    """A second shared object, core.WORK/name, with these edits of the
    translation. An edit is (file, old, new), or (file, old, new, function) to
    change only inside that function. An old text that is not there raises
    Missing. Returns the path."""
    tree = core.WORK / 'translation/tree/build/port/v100'
    saved = {}
    try:
        for file, old, new, *function in edits:
            path = tree / file
            text = path.read_text()
            saved.setdefault(path, text)
            first, last = 0, len(text)
            if function:
                found = re.search(r'^\S[^;\n]*\b%s\([^;\n]*\)\n\{\n.*?^\}' % function[0], text, re.M | re.S)
                if not found:
                    raise Missing('%s: no function %s' % (file, function[0]))
                first, last = found.span()
            if old not in text[first:last]:
                raise Missing('%s: %r is not in %s' % (file, old, function[0] if function else 'the file'))
            path.write_text(text[:first] + text[first:last].replace(old, new) + text[last:])
        core.compile_and_link(core.WORK / name)
    finally:
        for path, text in saved.items():
            path.write_text(text)
    return core.WORK / name


FIRST = 'src/native/dos/adaptations.json or the tool. */\n'      # the end of the comment a file begins with
SWITCH = 'extern int planted_change;\n'


def planted(changes):
    """The edits of variant() for a library with all these changes, each (row,
    file, old text, new text) in the function of the row. @ in the new text is
    1 while the row runs with the token !N, N the number of the change from 1,
    and 0 while the states are made and in the other rows."""
    edits, files = [], set()
    for number, (row, file, old, new) in enumerate(changes, 1):
        if file not in files:
            files.add(file)
            edits.append((file, FIRST, FIRST + SWITCH))
        edits.append((file, old, new.replace('@', '(planted_change == %d)' % number), row))
    edits.append((changes[0][1], SWITCH, 'int planted_change;\n'))
    return edits


def load(rebuild, shared=None, real=False, screen=False):
    if rebuild or not (core.WORK / 'game.so').exists():
        core.build()
    types = json.loads((core.WORK / 'types.json').read_text())
    sides = core.Sides(shared or core.WORK / 'game.so', types)
    if real or screen:
        import function_diff_real
        return sides, function_diff_real.worlds(sides, screen=screen)
    return sides, world.worlds(sides)


NOT_THERE = {'cases': 0, 'equal': 0, 'different': 0, 'error': 'not on both sides'}


def run(sides, worlds, entries, cases, echo=False):
    records = {}
    for name, tokens in entries:
        start = time.time()
        key = name
        while key in records:
            key += '+'
        if name not in sides.functions or name not in sides.public:
            records[key] = dict(NOT_THERE)
        else:
            records[key] = joined([forked(sides, name, tokens, cases, worlds)])
        if os.environ.get('DIFF_TIMES'):
            print('time', key, round(time.time() - start, 1), flush=True)
        if echo:
            print(line(key, records[key], sides.functions.get(name, {'file': '?', 'line': 0})), flush=True)
    return records


def parallel(sides, worlds, entries, cases, jobs, part=None):
    """run() with the functions dealt out to several processes, in parts of
    `part` cases if that is given: a case begins from its world and its own
    seed, whatever ran before it."""
    part = part or cases
    parts = [(i, first) for i in range(len(entries)) for first in range(0, cases, part)]
    keys, seen = [], {}
    for name, _ in entries:
        keys.append(name + '+' * seen.get(name, 0))
        seen[name] = seen.get(name, 0) + 1
    workers = []
    slots.own()
    reads, writes = os.pipe()
    for job in range(jobs):
        path = core.WORK / ('records.%d.json' % job)
        pid = os.fork()
        if not pid:
            done = {}
            os.close(writes)
            while number := os.read(reads, 4):      # the next that no other has taken
                i, first = parts[int.from_bytes(number, 'little')]
                name, tokens = entries[i]
                if name in sides.functions and name in sides.public:
                    start = time.time()
                    with slots.one():
                        done['%s %d' % (keys[i], first)] = forked(sides, name, tokens, cases, worlds, first,
                                                                  min(first + part, cases))
                    if os.environ.get('DIFF_TIMES'):
                        print('time', keys[i], first, round(time.time() - start, 1), flush=True)
            path.write_text(json.dumps(done))
            os._exit(0)
        workers.append((pid, path))
    os.close(reads)
    for number in range(len(parts)):
        os.write(writes, number.to_bytes(4, 'little'))
    os.close(writes)
    merged = {}
    for pid, path in workers:
        _, status = os.waitpid(pid, 0)
        if status:
            raise RuntimeError('a worker ended with status %d' % status)
        merged.update(json.loads(path.read_text()))
        path.unlink()
    return {key: joined([merged['%s %d' % (key, first)] for first in range(0, cases, part)])
            if key + ' 0' in merged else dict(NOT_THERE) for key in keys}


def report(sides, records):
    return [line(k, r, sides.functions.get(k.rstrip('+'), {'file': '?', 'line': 0})) for k, r in records.items()]


def table(screen=False):
    out = []
    for row in (TABLE_SCREEN if screen else TABLE).split('\n'):
        words = row.split('#')[0].split()
        if words:
            out.append((words[0], words[1:]))
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('--build', action='store_true', help='translate and compile again')
    parser.add_argument('-n', type=int, default=200, help='cases for a function')
    parser.add_argument('-j', type=int, default=slots.AT_ONCE, help='processes')
    parser.add_argument('--repair', action='store_true', help='apply the known corrections first')
    parser.add_argument('--real', action='store_true', help='start from real missions, not from random worlds')
    parser.add_argument('--screen', action='store_true', help='real missions with a screen; the drawing rows')
    parser.add_argument('names', nargs='*')
    options = parser.parse_args()
    entries = [e for e in table(screen=options.screen) if not options.names or e[0] in options.names]
    shared = None
    if options.build or not (core.WORK / 'game.so').exists():
        core.build()
    if options.repair:
        shared = variant('game_repaired.so', REPAIRS)
    if options.screen:
        globals().update(LIMIT=300_000_000, ALARM=60)
    sides, worlds = load(False, shared, options.real, options.screen)
    records = parallel(sides, worlds, entries, options.n, options.j)
    text = report(sides, records)
    print('\n'.join(text))
    kind = '-screen' if options.screen else '-real' if options.real else ''
    (core.WORK / ('report%s.txt' % kind)).write_text('\n'.join(text) + '\n')
    (core.WORK / ('report%s.json' % kind)).write_text(json.dumps(records, indent=1))
    totals = {}
    for record in records.values():
        totals[verdict(record)] = totals.get(verdict(record), 0) + 1
    print('function_diff: %d functions, %s' % (len(records), ', '.join('%d %s' % (v, k) for k, v in sorted(totals.items()))))


if __name__ == '__main__':
    main()
