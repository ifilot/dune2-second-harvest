#!/usr/bin/env python3
"""Play the scripts of tests/native/dos/play with the translated game, without
window and with the virtual clock.

  python3 tests/native/dos/play_check.py [NAME ...]          check
  python3 tests/native/dos/play_check.py --renew [NAME ...]  after a change of
      timing: write the sums anew where every frame still shows its state;
      the states stay those that were looked at, so shifts do not add up
  python3 tests/native/dos/play_check.py --record NAME ...   write sums and
      states anew without a question; look at --pictures first
  python3 tests/native/dos/play_check.py --import NAME DIR SESSION
      make a script of a session that host_session.py has played into DIR

The sums of a frame are those of its picture and its colours, and "state":
a sum of the state of the game (facts.c: all records, the map, the random
generators, the clocks), so that a change that the picture does not show is
found too. A frame whose picture is as before and whose state is not is
counted apart in the message ("only the state").

Every script runs in two programs: plain (RelWithDebInfo) and with
AddressSanitizer and UBSan, which stop at the first report. Each run has to end
with status 0 and to print, for every "frame", the sums that stand behind it
in the script. The sums are those of the port; they were looked at, and the
regions that tools/dune2_play_session.py has pinned from the DOS game are
compared with DOS (pins). The game's files are read from binaries/game-v1.0.
Rejection: a script with one other sum has to count as shifted, one with
another sum of the state as shifted in the state only, and one in which the
order to a unit is left out as CHANGED.

A script is one of src/native/dos/host/script.c with these comments:
  #! clock DATE TIME       the date of the machine
  #! file NAME PATH        a text file beside the game, as in the session files
  #! hex NAME BYTES        the same from hexadecimal digits
  #! patch NAME CHUNK OFFSET BYTES   change a saved game, between two runs
  #! chance                see below
  #! run                   the program is started again for what follows
  frame # NAME mode M pixels SUM palette SUM state SUM
  #= LOOK FACTS            the state of that frame

THE STATE says what a frame is there for: the commands look and facts of the
host. A change of timing moves animations, turrets and random numbers, so all
sums change and tell nothing. A script "still does its job" when it ends as
before and in every frame the mission, house, level, input mode, question and
the player's structures are the same, and the picture looks alike: of 200
fields at most ALIKE differ by more than one step of 16 in brightness (not
judged while a question is asked, chance takes it). The number of the
player's units is kept but not judged, battles differ; while it is the same,
the selected one has to be of the same type and within NEAR tiles, the others
within three times that, but for carryalls and harvesters. Either way other
sums are a failure; the message says "shifted" (--renew does it) or "CHANGED":
look at --pictures, repair the script, then --record. A script with "#! chance" plays without
orders or at random: it has only to end as before.

PLAY_PROGRAMS=DIR takes DIR/plain/dune2 and DIR/stop/dune2 as they are.
PLAY_ONLY=plain (or stop) is --only for a run through run_all.py --quick.
PLAY_JOBS=N runs N programs at a time (default: all processors but two)."""
import argparse
import concurrent.futures
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.dont_write_bytecode = True
import adaptations_check as adaptations  # noqa: E402
import slots  # noqa: E402
from adaptations_check import HOST, ROOT, check, failures, run  # noqa: E402

sys.path.insert(0, str(ROOT / 'tools'))

WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/play_check'))
GAME = ROOT / 'binaries/game-v1.0'
CASES = Path(__file__).resolve().parent / 'play'
SESSIONS = ROOT / 'tests/dune2/play_session'
LIMIT = 1500        # host seconds for one run
ALIKE = 32          # fields
NEAR = 2            # tiles
FRAME = re.compile(r'^frame\b(?:\s*#\s*(\S+))?(?:\s+(mode \S+ pixels \S+ palette \S+(?: state \S+)?))?')
ANSWER = re.compile(r'^frame \d+ at (\S+) (mode \S+ pixels \S+ palette \S+(?: state \S+)?)')


def saved_chunk(data, wanted):
    at = 12
    while at + 8 <= len(data):
        size = int.from_bytes(data[at + 4:at + 8], 'big')
        if data[at:at + 4].decode('latin-1').strip() == wanted:
            return at + 8
        at += 8 + size + (size & 1)
    raise SystemExit('no chunk %s' % wanted)


def moved(old, new):
    """Units of the player that are not where they were; none when their
    number is another one: that is a battle. The selected unit is the one that
    a script gives orders. Carryalls and harvesters go where they like."""
    old, new = ([re.split('[@.]', unit) for unit in text.split(',') if unit] for text in (old, new))
    if len(old) != len(new):
        return []
    out = []
    for kind, x, y in new:
        if kind.strip('*') in ('0', '16'):
            continue
        near = NEAR if '*' in kind else 3 * NEAR
        if not any(kind == other and max(abs(int(x) - int(a)), abs(int(y) - int(b))) <= near for other, a, b in old):
            out.append('%s at %s.%s' % (kind, x, y))
    return out


def changed(wanted, got):
    """What differs between two states (LOOK FACTS); empty: the same scene."""
    if not wanted or not got:
        return ['no state']
    (look, *facts), (new_look, *new_facts) = wanted.split(), got.split()
    out = ['%s, was %s' % (new, old.partition('=')[2] or '-') for old, new in zip(facts, new_facts)
           if old != new and not old.startswith(('units=', 'at='))]
    out += ['unit ' + unit for unit in moved(facts[-1][3:], new_facts[-1][3:])]
    fields = sum(abs(int(a, 16) - int(b, 16)) > 1 for a, b in zip(look, new_look))
    alike = fields <= ALIKE or 'asked=1' in facts and 'asked=1' in new_facts
    return out + ([] if alike else ['%d fields look different' % fields])


def play(program, text, place, pictures=False):
    """Play a script; returns [[name, wanted, got, state wanted, state got]]
    and a list of problems."""
    shutil.rmtree(place, ignore_errors=True)
    saves = place / 'game'
    saves.mkdir(parents=True)
    clock, runs, patches, frames, problems, chance = None, [[]], [[]], [], [], False
    for line in text.splitlines():
        if line.startswith('#!'):
            kind, *rest = line[2:].split(None, 2)
            if kind == 'clock':
                clock = ' '.join(rest)
            elif kind == 'file':
                (saves / rest[0]).write_bytes((ROOT / rest[1]).read_bytes().replace(b'\r', b'').replace(b'\n', b'\r\n'))
            elif kind == 'hex':
                (saves / rest[0]).write_bytes(bytes.fromhex(rest[1]))
            elif kind == 'patch':
                patches[-1].append((rest[0], *rest[1].split(None, 2)))
            elif kind == 'chance':
                chance = True
            elif kind == 'run':
                runs.append([])
                patches.append([])
            else:
                raise SystemExit('unknown: ' + line)
            continue
        if line.startswith('#='):
            frames[-1][3] = line[2:].strip()
            continue
        found = FRAME.match(line)
        if found:
            name = found.group(1) or str(len(frames) + 1)
            frames.append([name, found.group(2), None, None, None])
            line = 'frame' + (' %s' % (place / (name + '.ppm')) if pictures else '') + '\nlook\nfacts'
        runs[-1].append(line)
    at = 0
    for number, lines in enumerate(runs, 1):
        script = place / ('run%d.script' % number)
        script.write_text('\n'.join(lines) + '\n')
        command = [program, '--headless', '--virtual-clock', '--script', script, '--saves', saves]
        command += ['--clock', clock] if clock else []
        try:
            done = run(*command, GAME, timeout=LIMIT, cwd=place,
                       env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0', UBSAN_OPTIONS='print_stacktrace=1'))
        except subprocess.TimeoutExpired:
            problems.append('run %d: no end after %d s' % (number, LIMIT))
            break
        (place / ('run%d.output' % number)).write_text(done.stdout + done.stderr)
        for line in done.stdout.splitlines():
            found = ANSWER.match(line)
            if found and at < len(frames):
                frames[at][2] = found.group(2)
                at += 1
            elif line.startswith('look '):
                frames[at - 1][4] = line[5:]
            elif line.startswith('facts '):
                frames[at - 1][4] += ' ' + line[6:]
        if done.returncode:
            report = re.search(r'runtime error.*|SUMMARY.*', done.stderr)
            problems.append('run %d: status %d %s' % (number, done.returncode, report.group(0) if report else
                                                      done.stderr.strip()[-200:]))
            break
        for name, chunk, offset, new in patches[number - 1]:
            data, new = bytearray((saves / name).read_bytes()), bytes.fromhex(new)
            start = saved_chunk(data, chunk) + int(offset)
            data[start:start + len(new)] = new
            (saves / name).write_bytes(data)
    different = [row[0] for row in frames if row[1] != row[2]]
    hidden = [row[0] for row in frames if row[1] != row[2] and row[1] and row[2] and
              row[1].partition(' state ')[0] == row[2].partition(' state ')[0]]
    if different and not problems:
        scenes = [] if chance else [(row[0], changed(row[3], row[4])) for row in frames]
        scenes = ['%s (%s)' % (name, ', '.join(what)) for name, what in scenes if what]
        problems.append('%s: %d of %d frames differ, the first is %s%s' % (
            'CHANGED' if scenes else 'shifted', len(different), len(frames), different[0],
            '; %d show something else: %s' % (len(scenes), '; '.join(scenes)) if scenes else
            '; each shows the state it was made for') + (
                '; in %d only the state differs, the first is %s' % (len(hidden), hidden[0]) if hidden else ''))
    return frames, problems


def programs(kinds=('plain', 'stop')):
    if os.environ.get('PLAY_PROGRAMS'):
        return {kind: Path(os.environ['PLAY_PROGRAMS']).resolve() / kind / 'dune2' for kind in ('plain', 'stop')}
    adaptations.WORK = WORK / 'translation'
    tree = adaptations.prepare(adaptations.translator())
    adaptations.check_translation(tree, adaptations.config())
    made = {}
    for kind, sanitize in (('plain', 'OFF'), ('stop', 'ON')):
        if kind not in kinds:
            continue
        out = WORK / kind
        done = run('cmake', '-S', HOST, '-B', out, '-G', 'Ninja', '-DSANITIZE=' + sanitize, '-DWINDOW=OFF',
                   '-DDUNE2_TRANSLATED=%s' % (tree / 'build/port/v100'),
                   '-DDUNE2_LOWER_INCLUDE=%s' % (tree / 'src/native/dos/include'))
        done = done if done.returncode else run('cmake', '--build', out, '--target', 'dune2')
        if done.returncode:
            sys.exit('FAIL: %s does not build\n%s' % (kind, (done.stdout + done.stderr)[-3000:]))
        made[kind] = out / 'dune2'
    return made


def with_sums(text, frames, states):
    left = iter(frames)
    lines = []
    for line in text.splitlines():
        if line.startswith('#='):
            continue
        if FRAME.match(line):
            name, _, got, looked_at, state = next(left)
            line = 'frame # %s %s\n#= %s' % (name, got, state if states else looked_at)
        lines.append(line)
    return '\n'.join(lines) + '\n'


# ---- a script from a session

def answers_by_name(text):
    """An answer to a question of the manual that is typed letter by letter
    becomes the command answer: which question comes is chance."""
    import dune2_play_session as sessions
    import dune2_version
    words = {row[2].lower() for row in sessions.Questions(GAME, dune2_version.get('v100')).list}

    def typed(found):
        word = ''.join({'space': ' '}.get(key, key[-1]) for key in re.findall(r'^key (\S+)', found.group(), re.M))
        return 'answer\n' + found.group().splitlines()[-1] + '\n' if word.lower() in words else found.group()
    return re.sub(r'(?:^key (?:shift\+)?(?:\w|space)\nat \S+\n){4,}', typed, text, flags=re.M)


def convert(name, folder, session):
    """The commands without what only the polling of host_session.py needs:
    of the frames between two inputs the last stays, at its time."""
    import dune2_play_session as sessions
    data = json.loads((SESSIONS / (session + '.json')).read_text())
    report = json.loads((folder / 'report.json').read_text())
    out = ['# %s' % ('The first mission: menus, a slab built, a trike moved.' if session == 'session' else data['note']), '# From tests/dune2/play_session/%s.json.' % session]
    if data.get('clock'):
        out.append('#! clock ' + data['clock'])
    for file, source in data.get('files', {}).items():
        out.append('#! hex %s %s' % (file, source['hex'].replace(' ', '')) if isinstance(source, dict) else
                   '#! file %s tests/dune2/play_session/%s' % (file, source))
    script, _ = sessions.load_script(SESSIONS / (session + '.json'))
    patches = [action[1:] for point in script['checkpoints'] for action in point.get('actions', [])
               if action[0] == 'patch_saved']
    count = data.get('runs', 1)
    for number in range(1, count + 1):
        answers = [ANSWER.match(line) for line in (folder / ('run%d.answers' % number)).read_text().splitlines()]
        answers = iter([found for found in answers if found])
        last = None                              # (time, sums) of a frame not written yet
        since = 0.0
        for line in (folder / ('run%d.script' % number)).read_text().splitlines():
            word = line.split()[0]
            if word == 'echo':
                continue
            if word == 'frame':
                last = next(answers).groups()
                continue
            if word == 'wait':
                continue
            if last:
                out.append('at ' + last[0])
                if float(last[0]) - since >= 1:   # not the short pauses in an action
                    out.append('frame # %d-%d %s' % (number, float(last[0]), last[1]))
                since, last = float(last[0]), None
            out.append(line)
        if last:
            out += ['at ' + last[0], 'frame # %d-%d %s' % (number, float(last[0]), last[1])]
        if number < count:
            out += ['#! patch ' + ' '.join(str(word) for word in patch) for patch in patches] + ['#! run']
    if not all(row['status'] in ('recorded', 'pass') for row in report['checkpoints']):
        sys.exit('the session did not pass')
    CASES.mkdir(exist_ok=True)
    (CASES / (name + '.script')).write_text(answers_by_name('\n'.join(out) + '\n'))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--record', action='store_true')
    parser.add_argument('--renew', action='store_true')
    parser.add_argument('--import', dest='take', action='store_true')
    parser.add_argument('--only', choices=('plain', 'stop'), default=os.environ.get('PLAY_ONLY'))
    parser.add_argument('--pictures', action='store_true')
    parser.add_argument('names', nargs='*')
    args = parser.parse_args()
    if args.take:
        return convert(args.names[0], Path(args.names[1]), args.names[2])
    if not (GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % GAME)
        return 77
    texts = {path.stem: path.read_text() for path in sorted(CASES.glob('*.script'))
             if not args.names or path.stem in args.names}
    check(texts, 'no scripts')
    kinds = [args.only] if args.only else ['plain'] if args.record or args.renew else ['plain', 'stop']
    made = programs(kinds)
    work = [(kind, name, text) for name, text in texts.items() for kind in kinds]
    if not args.record and not args.renew and not args.names:
        text = texts['move']
        sums = re.search(r'^frame #.* pixels (\S+)', text, re.M).group(1)
        gone, after = list(re.finditer(r'^press .*\n(?:.*\n)*?release .*\n', text, re.M))[-1].span()
        state = re.search(r'^frame #.* state (\S+)', text, re.M).group(1)
        work += [('plain', 'move (other sum)', text.replace(sums, '0' * 16, 1)),
                 ('plain', 'move (other state sum)', text.replace(state, '0' * 16, 1)),
                 ('plain', 'move (order left out)', text[:gone] + text[after:])]
    begun = time.monotonic()
    total = dict.fromkeys(kinds, 0)
    with concurrent.futures.ThreadPoolExecutor(int(os.environ.get('PLAY_JOBS', slots.AT_ONCE))) as pool:
        jobs = {pool.submit(slots.placed, play, made[kind], text, WORK / 'runs' / kind / re.sub(r'\W+', '-', name), args.pictures):
                (kind, name, text) for kind, name, text in sorted(work, key=lambda job: (job[0], -len(job[2])), reverse=False)}
        for job in concurrent.futures.as_completed(jobs):
            (kind, name, text), (frames, problems) = jobs[job], job.result()
            if '(' in name:
                verdict = 'shifted' if 'sum' in name else 'CHANGED'
                check(len(problems) == 1 and problems[0].startswith(verdict) and
                      ('in 1 only the state differs' in problems[0]) == ('state' in name),
                      'rejection: %s: %s' % (name, problems))
                print('rejection: %s: %s' % (name, '; '.join(problems)))
                continue
            if args.record:
                problems = [text for text in problems if 'differ' not in text]
            if args.renew:
                problems = [text for text in problems if not text.startswith('shifted')]
            if (args.record or args.renew) and not problems:
                (CASES / (name + '.script')).write_text(with_sums(text, frames, args.record))
            check(not problems, '%s %s: %s' % (kind, name, '; '.join(problems)))
            total[kind] += len(frames)
            if args.names:
                print('%s %s: %d frames%s' % (kind, name, len(frames), '' if problems else ', as recorded'))
    print('%d scripts, %s, %.0f s, %d failures' % (
        len(texts), ', '.join('%s %d frames' % pair for pair in total.items()), time.monotonic() - begun, len(failures)))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
