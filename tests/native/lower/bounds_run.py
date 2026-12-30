"""Play the translated game with every index checked against its object.

  PORT_LOWER=<this clone> python3 tests/native/lower/bounds_run.py [--no-sessions]
  PORT_LOWER=<this clone> python3 tests/native/lower/bounds_run.py --v107

DOS checks no index, and the game reaches one object through another in
places: what lies there is the next object of the original's data segment,
on the host whatever the linker put there. With --bounds, or with
DUNE2_LOWER_BOUNDS in the environment as here, the translator wraps every
index that is not a constant:

  LOWER_BOUND_*   against a dimension it knows: a declared array, an object
                  cast or taken by address, a pointer of pointer_dimensions
                  in adaptations.json, the count of a block routine;
  LOWER_REACH_*   against the named object of the program that the pointer
                  stands in when the program runs (nm -S of the program,
                  given to it through DOS_LOWER_OBJECTS).

Built with -DDOS_LOWER_CHECK_BOUNDS -DDOS_LOWER_LOG_INDEX the program names
each place once on stderr and goes on. Played: the script of
tests/native/dos/program_check.py, the same with an hour of the mission,
and the sessions of tests/native/dos/dos_compare.json against the
recordings of the original (DUNE2_DOS_REFERENCES; without them these are
named as not run). Prints the places that fired; they are the result, and
the exit status is 0 whether or not there are any. --v107: the program of
v1.07 on the two scripts (there are no recordings of v1.07 under DOS).

Rejections, which decide the exit status:
  - reach_case.c: the survey names every line marked "survey" with its
    kind and no other; the run names every line marked "report", no other;
  - without the list of objects none of its LOWER_REACH places is named;
  - map.c without adaptation S1: the survey names line 426 (an object cast
    to another type and indexed) and the program run names it;
  - stratmap.c without adaptation D2: the survey names line 662.
"""
import json
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
os.environ.setdefault('DUNE2_PORT_BUILD', str(ROOT / ('build/dune2/bounds-run-v107' if '--v107' in sys.argv[1:]
                                                      else 'build/dune2/bounds-run')))
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / 'tests/native/dos'))
import adaptations_check as adaptations  # noqa: E402
import program_check  # noqa: E402
import dos_compare_check as sessions  # noqa: E402

FLAGS = ['-DDOS_LOWER_CHECK_BOUNDS', '-DDOS_LOWER_LOG_INDEX']
PLACE = re.compile(r'^dos (bound|reach) (\S+):(\d+): (.*)$', re.M)
WORK = Path(os.environ['DUNE2_PORT_BUILD'])
failures = []


def check(good, text):
    if not good:
        failures.append(text)
        print('FAIL: ' + text)


def objects(program):
    """The named objects of a program, for DOS_LOWER_OBJECTS."""
    path = Path(str(program) + '.objects')
    listing = subprocess.run(['nm', '-S', '--defined-only', str(program)], capture_output=True, text=True, check=True)
    path.write_text(listing.stdout)
    return path


def places(text, into, run):
    """The places a run names, each with its first report; a place can have
    a line for each index."""
    found = PLACE.findall(text)
    for kind, file, line, rest in found:
        runs = into.setdefault((file, int(line)), (kind, rest, []))[2]
        if run not in runs:
            runs.append(run)
    return len({(file, line) for _, file, line, _ in found})


def case():
    """reach_case.c through the translator: the marked lines, no others."""
    out = WORK / 'case'
    out.mkdir(parents=True, exist_ok=True)
    source = HERE / 'reach_case.c'
    (out / 'case.json').write_text(json.dumps({'pointer_dimensions': {'pool': 4}}))
    lowered = subprocess.run([sys.executable, str(ROOT / 'tools/dune2_port_lower.py'), '--no-helpers', '--config',
                              str(out / 'case.json'), str(source), '--out', str(out)], capture_output=True, text=True)
    check(lowered.returncode == 0, 'reach_case.c is not translated\n' + lowered.stdout + lowered.stderr)
    if lowered.returncode:
        return
    lines = source.read_text().split('\n')
    report = json.loads((out / 'reach_case.c.json').read_text())
    marked = {(number + 1, match.group(1)) for number, line in enumerate(lines)
              for match in [re.search(r'/\* survey: (.*?) \*/', line)] if match}
    named = {(site['line'], site['kind']) for site in report['reach_sites'] if site['function'] == 'survey'}
    check(named == marked and marked, 'reach_case.c, survey: not named %s, named without a mark %s'
          % (sorted(marked - named), sorted(named - marked)))
    print('reach_case.c: the survey names %d of %d marked lines with their kind (%d kinds), %d others'
          % (len(named & marked), len(marked), len({kind for _, kind in marked}), len(named - marked)))
    program = out / 'case'
    built = subprocess.run(['gcc', '-std=c17', '-fsigned-char', '-fno-strict-aliasing', '-O1', *FLAGS,
                            '-I' + str(out / 'include'), '-I' + str(ROOT / 'src/native/dos/include'),
                            '-x', 'c', str(out / 'reach_case.c'), str(HERE / 'support.c'), '-o', str(program)],
                           capture_output=True, text=True)
    check(built.returncode == 0, 'reach_case.c does not compile\n' + built.stderr[:3000])
    if built.returncode:
        return
    wanted = {number + 1 for number, line in enumerate(lines) if '/* report' in line}
    done = subprocess.run([str(program)], capture_output=True, text=True,
                          env=dict(os.environ, DOS_LOWER_OBJECTS=str(objects(program))))
    named = {int(line) for _, _, line, _ in PLACE.findall(done.stderr)}
    check(named == wanted, 'reach_case.c: lines %s named, %s marked' % (sorted(named), sorted(wanted)))
    print('reach_case.c: %d of %d marked lines named, %d others' % (len(named & wanted), len(wanted),
                                                                   len(named - wanted)))
    twice = {number + 1 for number, line in enumerate(lines) if '/* report twice' in line}
    times = [sum(int(line) == number for _, _, line, _ in PLACE.findall(done.stderr)) for number in sorted(twice)]
    check(twice and times == [2] * len(twice), 'reach_case.c: the line with two indexes that leave is named %s times'
          % times)
    print('reach_case.c: a place with the indexes 4, 5, 4 is named %s times' % ', '.join(map(str, times)))
    bare = subprocess.run([str(program)], capture_output=True, text=True,
                          env={k: v for k, v in os.environ.items() if k != 'DOS_LOWER_OBJECTS'})
    reach = {int(line) for kind, _, line, _ in PLACE.findall(bare.stderr) if kind == 'reach'}
    bound = {int(line) for kind, _, line, _ in PLACE.findall(bare.stderr) if kind == 'bound'}
    check(not reach and bound and bound < wanted, 'reach_case.c without the list of objects: %s, %s'
          % (sorted(reach), sorted(bound)))
    print('rejection: without the list of objects %d of the %d lines are named (those with a known dimension)'
          % (len(bound), len(wanted)))
    # The wrappers are an option: without it the text has none.
    plain = WORK / 'case-plain'
    lowered = subprocess.run([sys.executable, str(ROOT / 'tools/dune2_port_lower.py'), '--no-helpers', '--config',
                              str(out / 'case.json'), str(source), '--out', str(plain)], capture_output=True,
                             text=True, env={k: v for k, v in os.environ.items() if k != 'DUNE2_LOWER_BOUNDS'})
    with_option = len(re.findall(r'LOWER_(?:BOUND|REACH)_', (out / 'reach_case.c').read_text()))
    without = len(re.findall(r'LOWER_(?:BOUND|REACH)_', (plain / 'reach_case.c').read_text())) \
        if lowered.returncode == 0 else -1
    check(with_option and without == 0, 'reach_case.c: %d checks with the option, %d without' % (with_option, without))
    print('reach_case.c: %d checks in the text with the option, %d without it' % (with_option, without))


def without(tree, identity, name):
    """The translation of one file without one adaptation: (folder, report)."""
    config = adaptations.config()
    config['adaptations'] = [entry for entry in config['adaptations'] if entry.get('id') != identity]
    assert len(config['adaptations']) == len(adaptations.config()['adaptations']) - 1, identity
    config['order_sites'] = [entry for entry in config.get('order_sites') or () if entry['file'] == name]
    side = tree / ('build/port/without-' + identity)
    (tree / ('without-%s.json' % identity)).write_text(json.dumps(config))
    adaptations.run(sys.executable, 'tools/dune2_port_lower.py', '--config', 'without-%s.json' % identity,
                    '--out', side, '--source-root', 'src/dune2', 'src/dune2/' + name, cwd=tree)
    return side, json.loads((side / (name + '.json')).read_text())


def version107():
    """The program of v1.07 with the checks, on the two scripts."""
    import v107_tree
    game = ROOT / 'build/dune2/v107-files/game'
    if not (game / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s (make original)' % game)
        return 77
    tree = v107_tree.prepare(adaptations.translator())
    status, totals, text = v107_tree.translate(tree, v107_tree.CONFIG)
    check(status == 0 and not totals.get('errors') and not totals.get('compile_failed'),
          'v1.07, translation: status %d %s\n%s' % (status, totals, text[-2000:]))
    if failures:
        return 1
    print('v1.07, checked in the translated files: %s; indexes that are not constants and not checked: %d'
          % (', '.join('%d %s' % (count, name) for name, count in sorted(totals['checked_indexes'].items())),
             totals['unchecked_indexes']))
    program_check.GAME = game
    program_check.OPTIONS = ['-DDUNE2_V107=ON', '-DCMAKE_C_FLAGS=' + ' '.join(FLAGS)]
    program = program_check.build(tree, 'bounds-v107', 'OFF')
    os.environ['DOS_LOWER_OBJECTS'] = str(objects(program))
    found = {}
    short = program_check.SCRIPT
    for name, script in (('script of program_check', short),
                         ('an hour of the mission', short.replace('wait 600\n', 'wait 3600\n'))):
        program_check.SCRIPT = script
        status, frames, text = program_check.play(program, 'bounds-v107')
        check('objects of the program are known' in text and ' 0 objects' not in text,
              'v1.07, %s: the program did not read the list of its objects' % name)
        print('v1.07, %s: exit %d, %d frames, %d places' % (name, status, len(frames), places(text, found, name)))
    print('v1.07: %d places fired:' % len(found))
    for (file, line), (kind, rest, runs) in sorted(found.items()):
        print('  %s:%d %s %s [%s]' % (file, line, kind, rest, ', '.join(runs)))
    print('%d failures' % len(failures))
    return 1 if failures else 0


def main():
    # Every translation made from here on, also through the helpers of
    # other checks, carries the wrappers.
    os.environ['DUNE2_LOWER_BOUNDS'] = '1'
    if '--v107' in sys.argv[1:]:
        return version107()
    case()
    if not (program_check.GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % program_check.GAME)
        return 77
    tree = adaptations.prepare(adaptations.translator())
    adaptations.check_translation(tree, adaptations.config())
    total = json.loads((tree / 'build/port/v100/report.json').read_text())['total']
    print('checked in the translated files: %s; indexes that are not constants and not checked: %d'
          % (', '.join('%d %s' % (count, name) for name, count in sorted(total['checked_indexes'].items())),
             total['unchecked_indexes']))
    program_check.OPTIONS = ['-DCMAKE_C_FLAGS=' + ' '.join(FLAGS)]
    program = program_check.build(tree, 'bounds', 'OFF')
    os.environ['DOS_LOWER_OBJECTS'] = str(objects(program))
    found = {}
    short = program_check.SCRIPT
    long_script = short.replace('wait 600\n', 'wait 3600\n')
    assert long_script != short
    for name, script in (('script of program_check', short), ('an hour of the mission', long_script)):
        program_check.SCRIPT = script
        status, frames, text = program_check.play(program, 'bounds')
        check('objects of the program are known' in text and ' 0 objects' not in text,
              '%s: the program did not read the list of its objects' % name)
        print('%s: exit %d, %d frames, %d places' % (name, status, len(frames), places(text, found, name)))
    program_check.SCRIPT = short

    if '--no-sessions' in sys.argv[1:]:
        print('sessions of dos_compare.json: left out (--no-sessions)')
    else:
        names = [name for name in sessions.STILL
                 if (sessions.REFERENCES / name / 'reference/reference.json').is_file()]
        missing = [name for name in sessions.STILL if name not in names]
        if missing:
            print('NOT RUN: sessions %s: no recording in %s' % (', '.join(missing), sessions.REFERENCES))

        def one(name):
            out = WORK / 'sessions' / name
            status, rows, last, stopped = sessions.play(program, name, sessions.REFERENCES / name / 'reference',
                                                        out, sessions.STILL[name])
            text = ''.join(path.read_text(errors='replace') for path in sorted(out.glob('run*.errors')))
            return status, last, text
        with ThreadPoolExecutor(sessions.AT_ONCE) as pool:
            for name, (status, last, text) in zip(names, pool.map(one, names)):
                check('objects of the program are known' in text, 'session %s: no list of objects read' % name)
                print('session %s: %s; %d places' % (name, last.split(';')[0], places(text, found, 'session ' + name)))

    print('%d places fired:' % len(found))
    for (file, line), (kind, rest, runs) in sorted(found.items()):
        print('  %s:%d %s %s [%s]' % (file, line, kind, rest, ', '.join(runs)))

    # Rejections with the game itself: the two adaptations of this class
    # taken out again.
    side, report = without(tree, 'S1', 'game/map.c')
    sites = [site for site in report['reach_sites'] if site['line'] == 426]
    check(any(site['kind'] == 'object cast to another type and indexed' for site in sites),
          'without S1 the survey does not name map.c:426: %s' % sites)
    print('rejection: without adaptation S1 the survey names map.c:426: %s'
          % '; '.join('%(kind)s, %(object)s' % site for site in sites))
    target = tree / 'build/port/v100/game/map.c'
    good = target.read_bytes()
    target.write_bytes((side / 'game/map.c').read_bytes())
    status, frames, text = program_check.play(program_check.build(tree, 'bounds', 'OFF'), 'bounds-rejection')
    target.write_bytes(good)
    fired = re.findall(r'^dos (?:bound|reach) (\S*map\.c):(426): (.*)', text, re.M)
    check(fired, 'without S1 the run does not name map.c:426')
    print('rejection: without adaptation S1 exit %d, %s' % (
        status, 'named: %s:%s %s' % fired[0] if fired else 'NO PLACE NAMED'))
    side, report = without(tree, 'D2', 'ui/stratmap.c')
    sites = [site for site in report['reach_sites'] if site['line'] in (662, 663)]
    check(any('variable offset' in site['kind'] for site in sites),
          'without D2 the survey does not name stratmap.c:662: %s' % sites)
    print('rejection: without adaptation D2 the survey names stratmap.c:662: %s'
          % '; '.join('%(kind)s, %(object)s, %(detail)s' % site for site in sites))
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
