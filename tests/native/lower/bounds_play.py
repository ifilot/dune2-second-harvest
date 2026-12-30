#!/usr/bin/env python3
"""The play scripts through the program with every index checked.

  PORT_LOWER=<this clone> python3 tests/native/lower/bounds_play.py [--callers] [NAME ...]
  PORT_LOWER=<this clone> python3 tests/native/lower/bounds_play.py --v107 [--callers] [NAME ...]

The scripts of tests/native/dos/play (play_check.py) play every house and
campaign, and some are made to reach places behind objects. Here they run
in the program that is translated with --bounds and compiled with
-DDOS_LOWER_CHECK_BOUNDS -DDOS_LOWER_LOG_INDEX (docs/classic.md,
Outside the map): it names every index that leaves its
object and goes on.

What is known to leave its object are tile numbers outside the map, in the
functions of KNOWN below, each into the parts of the room around the map
(PARTS) that are listed for it. Anything else is NEW and fails the check:
another function, another part, another object, a report of a pointer that
leaves its object. A NEW one is to be understood, not only added to the table.

v1.0: every script has to end as in play_check.py too, with the sums of its
frames as they are recorded: the checks must not change what the game does.
--v107: there are no scripts of v1.07. The scripts of v1.0 are played with
the program and the files of v1.07 for the reports only: the sums are other
ones, and a script that waits for a state v1.07 does not reach ends early
(counted, not a failure).
--callers: each run under gdb, which prints for every report the functions
that called (about twice the time; needs gdb).

Rejections (v1.0, when no names are given): the program without adaptation
S1 plays the script move, and map.c:426 has to be NEW; a crater behind row
64 and a function that is not in the table, made up, have to be NEW.

Each version takes about a minute with eight at a time (PLAY_JOBS). run_all.py
has v1.0 (bounds_play_check.py).
"""
import concurrent.futures
import json
import os
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
V107 = '--v107' in sys.argv[1:]
CALLERS = '--callers' in sys.argv[1:]
os.environ.setdefault('DUNE2_PORT_BUILD', str(ROOT / ('build/dune2/bounds-play-v107' if V107
                                                      else 'build/dune2/bounds-play')))
os.environ['DUNE2_LOWER_BOUNDS'] = '1'      # every translation from here on carries the checks
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / 'tests/native/dos'))
sys.path.insert(0, str(HERE))
import adaptations_check as adaptations  # noqa: E402
import play_check  # noqa: E402
import slots  # noqa: E402
from bounds_run import FLAGS, PLACE, objects, without  # noqa: E402

WORK = Path(os.environ['DUNE2_PORT_BUILD'])
JOBS = int(os.environ.get('PLAY_JOBS', slots.AT_ONCE))
failures = []

# What a tile number outside the map reaches (map_records, 4096 tiles): the
# name of the part, first and last number, what is there.
PARTS = (
    ('mark', -1, -1, 'the number 12345678h in front of the map, as in DOS'),
    ('front', -4096, -2, 'in front of the map: zero here (dos_map_room); in DOS memory '
                         'behind slot 9, the same bytes as tile + 16384'),
    ('row 64', 4096, 4159, 'units 0 and 1 in DOS, kept equal here (R1, R3, R4)'),
    ('behind', 4160, 16382, 'room behind the map (dos_map_room, R1); in DOS units 2 and up, the other pools, then '
                            'memory behind slot 9: not reproduced'),
    ('last', 16383, 16383, 'zero here; in DOS the number in front of the map again'),
)
# The functions that are known to leave the map, and the parts each may
# reach. Both versions. Another function, another
# part or another object is NEW.
KNOWN = {
    'effect_start': 'row 64, behind',           # sets TILE_EXPLOSION
    'effect_cancel': 'row 64, behind',
    'effect_terrain': 'row 64',                 # writes the crater
    'effect_trigger': 'row 64, behind',
    'effect_stop': 'row 64, behind',            # clears TILE_EXPLOSION
    'Is_Mapped': 'row 64, behind',
    'map_render': 'row 64, behind, last',
    'Terrain_Type': 'mark, front, row 64, behind',
    'Search_For_Spice': 'front, behind',
    'Cell_Unit': 'front',
    'Cell_Building': 'mark, front',
    'map_fog_edge': 'mark, front, row 64',
    'wall_connect': 'front',
}
DEFINITION = re.compile(r'^[A-Za-z_][\w \*]*?\b(\w+)\(')


def function_of(tree, file, line):
    """The function of the source that a line is in."""
    path = tree / file
    if not path.is_file():              # v1.0's reports give the name alone
        path = next(iter(sorted((tree / 'src/dune2').rglob(Path(file).name))), None)
    if path is None:
        return '?'
    lines = path.read_text(errors='replace').splitlines()
    for text in reversed(lines[:line]):
        found = DEFINITION.match(text)
        if found and not text.rstrip().endswith(';'):
            return found.group(1)
    return '?'


def part_of(index):
    for name, first, last, _text in PARTS:
        if first <= index <= last:
            return name
    return None


def check(good, text):
    if not good:
        failures.append(text)
        print('FAIL: ' + text)


def build(tree, name, extra=()):
    out = WORK / name
    made = adaptations.run('cmake', '-S', adaptations.HOST, '-B', out, '-G', 'Ninja', '-DSANITIZE=OFF', '-DWINDOW=OFF',
                           *extra, '-DCMAKE_C_FLAGS=' + ' '.join(FLAGS),
                           '-DDUNE2_TRANSLATED=%s' % (tree / 'build/port/v100'),
                           '-DDUNE2_LOWER_INCLUDE=%s' % (tree / 'src/native/dos/include'))
    made = made if made.returncode else adaptations.run('cmake', '--build', out, '--target', 'dune2')
    if made.returncode:
        sys.exit('FAIL: %s does not build\n%s' % (name, (made.stdout + made.stderr)[-3000:]))
    return out / 'dune2'


FRAME = re.compile(r'^#(\d+)\s+(?:0x[0-9a-f]+ in )?(\w+) \((.*)$', re.M)
REPORT = re.compile(r'line=(?:\w+@entry=)?(\d+), index=(?:\w+@entry=)?(-?\d+), .*file=0x[0-9a-f]+ "([^"]+)"')


def under_gdb(program):
    """A program that runs the real one in gdb and prints who called for
    each report (--callers)."""
    commands = WORK / 'callers.gdb'
    commands.write_text('set pagination off\nset confirm off\nbreak dos_bound_report\ncommands\nsilent\n'
                        'bt 7\ncontinue\nend\nrun\n')
    wrapper = WORK / 'callers.sh'
    wrapper.write_text('#!/bin/sh\nexec gdb -q -batch -return-child-result -x %s --args %s "$@"\n' % (commands, program))
    wrapper.chmod(0o755)
    return wrapper


def callers(output):
    """{(file, line): {chain of functions: [indexes]}} from the frames gdb
    printed."""
    chains, at, names = {}, None, []

    def close():
        if at:
            short = [name for i, name in enumerate(names) if not i or names[i - 1] != name]
            chains.setdefault(at[:2], {}).setdefault(' < '.join(short[:4]), []).append(at[2])
    for number, name, rest in FRAME.findall(output):
        if number == '0':
            close()
            found = REPORT.search(rest)
            at, names = (found.group(3), int(found.group(1)), int(found.group(2))) if found else None, []
        elif not name.startswith(('lower_bound_', 'lower_reach_')):
            names.append(name)
    close()
    return chains


def one(program, name, text, folder):
    """(problems of play_check, places named, whether the list of objects
    was read, who called)."""
    place = WORK / folder / re.sub(r'\W+', '-', name)
    _frames, problems = play_check.play(program, text, place)
    output = ''.join(path.read_text(errors='replace') for path in sorted(place.glob('run*.output')))
    return (problems, PLACE.findall(output), 'objects of the program are known' in output and ' 0 objects' not in output,
            callers(output) if CALLERS else {})


def play_all(program, texts, folder):
    os.environ['DOS_LOWER_OBJECTS'] = str(objects(program))
    found, ended, read, chains = {}, {}, True, {}
    runner = under_gdb(program) if CALLERS else program
    with concurrent.futures.ThreadPoolExecutor(JOBS) as pool:
        jobs = {name: pool.submit(slots.placed, one, runner, name, text, folder)
                for name, text in sorted(texts.items(), key=lambda item: -len(item[1]))}
        for name in sorted(jobs):
            problems, named, objects_read, called = jobs[name].result()
            ended[name] = problems
            read = read and objects_read
            for kind, file, line, rest in named:
                found.setdefault((file, int(line)), {}).setdefault('%s %s' % (kind, rest), []).append(name)
            for place, by_chain in called.items():
                for chain, indexes in by_chain.items():
                    chains.setdefault(place, {}).setdefault(chain, []).extend(indexes)
    check(read, 'a run did not read the list of its objects')
    return found, ended, chains


def show(tree, found, chains):
    """Print every place with its function and the parts it reaches;
    returns those that are NEW."""
    new, parts_seen = [], set()
    for (file, line), kinds in sorted(found.items()):
        scripts = sorted({name for names in kinds.values() for name in names})
        function = function_of(tree, file, line)
        indexes, reasons = {}, []
        for detail in kinds:
            match = re.match(r'bound index (-?\d+) dimension 4096$', detail)
            if not match:
                reasons.append(detail)
                continue
            part = part_of(int(match.group(1)))
            if part is None:
                reasons.append(detail)
            else:
                indexes.setdefault(part, []).append(int(match.group(1)))
        allowed = KNOWN.get(function)
        if allowed is None:
            reasons.append('no function known to leave the map')
        else:
            reasons += ['part "%s" is not known for it' % part for part in indexes if part not in allowed.split(', ')]
        print('  %s:%d %s in %d scripts (%s%s): %s' % (Path(file).name, line, function, len(scripts),
                                                       ', '.join(scripts[:3]), ', ...' if len(scripts) > 3 else '',
                                                       'NEW: ' + '; '.join(reasons) if reasons else 'known'))
        for name, _first, _last, _text in PARTS:
            if name in indexes:
                parts_seen.add(name)
                print('      %-7s %d..%d (%d numbers)' % (name, min(indexes[name]), max(indexes[name]),
                                                          len(indexes[name])))
        for chain, called in sorted(chains.get((file, line), {}).items()):
            print('      called: %s: %d..%d' % (chain, min(called), max(called)))
        if reasons:
            new.append('%s:%d' % (Path(file).name, line))
    for name, first, last, text in PARTS:
        if name in parts_seen:
            print('  %-7s %d..%d: %s' % (name, first, last, text))
    return new


def main():
    names = [name for name in sys.argv[1:] if not name.startswith('--')]
    texts = {path.stem: path.read_text() for path in sorted(play_check.CASES.glob('*.script'))
             if not names or path.stem in names}
    check(texts, 'no scripts')
    if V107:
        import v107_tree
        game = ROOT / 'build/dune2/v107-files/game'
        if not (game / 'DUNE.PAK').is_file():
            print('NOT RUN: no game files in %s (make original)' % game)
            return 77
        tree = v107_tree.prepare(adaptations.translator())
        status, totals, text = v107_tree.translate(tree, v107_tree.CONFIG)
        check(status == 0 and not totals.get('errors'), 'v1.07 is not translated\n' + text[-2000:])
        if failures:
            return 1
        play_check.GAME = game
        program = build(tree, 'bounds', ['-DDUNE2_V107=ON'])
        found, ended, chains = play_all(program, texts, 'runs')
        early = sorted(name for name, problems in ended.items() if any('differ' not in text for text in problems))
        print('v1.07: %d scripts of v1.0 played with the program and files of v1.07; %d played to their end, '
              '%d ended early%s' % (len(texts), len(texts) - len(early), len(early),
                                    ': ' + ', '.join(early) if early else ''))
        for name in early:
            print('    %s: %s' % (name, '; '.join(ended[name])[:200]))
        print('v1.07: %d places named:' % len(found))
        new = show(tree, found, chains)
        check(not new, 'NEW places: %s' % ', '.join(new))
        print('%d failures' % len(failures))
        return 1 if failures else 0

    if not (play_check.GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % play_check.GAME)
        return 77
    tree = adaptations.prepare(adaptations.translator())
    adaptations.check_translation(tree, adaptations.config())
    total = json.loads((tree / 'build/port/v100/report.json').read_text())['total']
    wrapped = len(re.findall(r'LOWER_(?:BOUND|REACH)_', (tree / 'build/port/v100/game/map.c').read_text()))
    check(wrapped, 'the translation carries no checks')
    print('checks in the translated files: %s' % ', '.join('%d %s' % (count, name) for name, count in
                                                           sorted(total['checked_indexes'].items())))
    program = build(tree, 'bounds')
    found, ended, chains = play_all(program, texts, 'runs')
    bad = {name: problems for name, problems in ended.items() if problems}
    for name, problems in sorted(bad.items()):
        check(False, '%s: %s' % (name, '; '.join(problems)[:300]))
    print('%d scripts played, %d with the sums of their frames as recorded' % (len(texts), len(texts) - len(bad)))
    print('%d places named:' % len(found))
    new = show(tree, found, chains)
    check(not new, 'NEW places: %s' % ', '.join(new))

    if not names:
        side, _report = without(tree, 'S1', 'game/map.c')
        target = tree / 'build/port/v100/game/map.c'
        good = target.read_bytes()
        target.write_bytes((side / 'game/map.c').read_bytes())
        try:
            broken = build(tree, 'bounds')
            found, _ended, _chains = play_all(broken, {'move': texts['move']}, 'rejection')
        finally:
            target.write_bytes(good)
        print('rejection: without adaptation S1 the script move names:')
        new = show(tree, found, {})
        check('map.c:426' in new, 'rejection: without S1 map.c:426 is not named as NEW: %s' % sorted(found))
        # The table itself: a crater behind row 64, and a function that is
        # not in it.
        print('rejection: two reports that were not seen:')
        new = show(tree, {('src/dune2/game/explosn.c', 554): {'bound index 4196 dimension 4096': ['made up']},
                          ('src/dune2/game/map.c', 1024): {'bound index -3 dimension 4096': ['made up']}}, {})
        check(new == ['explosn.c:554', 'map.c:1024'], 'rejection: the two made up reports are not both NEW: %s' % new)
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
