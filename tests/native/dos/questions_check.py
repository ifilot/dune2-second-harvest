#!/usr/bin/env python3
"""The questions about the manual, and --no-manual-questions (H1 of
adaptations.json), in both versions.

  python3 tests/native/dos/questions_check.py

The first mission of Atreides is won with the scenario of the session
native_next, as in play/next.script, on the virtual clock. After the map of the
campaign the original asks a question. For each of classic100 and classic107
in the executable of the launcher:
  asked      as delivered: the question comes, the right answer is taken, and
             the second mission begins
  left out   with --no-manual-questions the same clicks without an answer lead
             into the second mission, and no question was open at any of the
             moments looked at
  not both   those clicks without the option do not get there: the question
             holds the game. This is also the rejection of a switch that is
             wired the wrong way round or not at all
  menu       under Xvfb the switch of the menu is set to OFF and the engine
             started from there, with the clicks of "left out"; and once more by
             a second start, which finds the switch remembered
That nothing else is changed without the option is shown by play_check.py,
pin_check.py, dos_compare_check.py and function_diff_check.py.
Ends with 77 without the game."""
import os
import re
import shutil
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import builds  # noqa: E402
import launcher_check as launcher  # noqa: E402
import xvfb  # noqa: E402
from adaptations_check import ROOT, check, failures, run  # noqa: E402

WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/questions'))
SESSION = ROOT / 'tests/native/dos/play/next.script'
READ_ON = 'click 61 150\nwait 0.7\n' * 8 + 'facts\n'
START = READ_ON + 'click 200 181\nuntil mission >= 2 20\nuntil mode >= 1 60\nwait 1\nfacts\nframe mission.ppm\nquit\n'
ANSWER = 'click 40 150\nwait 1\nclick 40 150\nuntil asked = 1 60\nfacts\nanswer\nwait 1\nkey Return\n' \
         'until asked = 0 20\nwait 6\n' + START


def beginning():
    """next.script to the map of the campaign, without its pictures."""
    lines = SESSION.read_text().splitlines()
    end = lines.index('at 252.580000000')
    return '\n'.join(line for line in lines[:end + 1] if not line.startswith(('frame', '#'))) + '\n'


# From the first page, with the version set: QUESTIONS OFF, PLAY; and PLAY alone.
MENU = {'menu': 'wait 30\nkey Enter\nkey Up\nkey Enter\nkey Down\nkey Enter\nwait 30\n',
        'menu-again': 'wait 30\nkey Enter\nkey Enter\nwait 30\n'}


def play(exe, name, engine, script, *options, menu=None):
    """(status, [facts], frames). menu: lines for --rehearse, in place of --engine"""
    place = WORK / name
    shutil.rmtree(place, ignore_errors=True)
    folder = place / 'saves' / engine
    folder.mkdir(parents=True)
    # v1.07 finds a section only behind CR LF (ini_get).
    scenario = (ROOT / 'tests/dune2/play_session/native_win.ini').read_bytes()
    (folder / 'SCENA001.INI').write_bytes(b'\r\n'.join(scenario.splitlines()) + b'\r\n')
    (folder / 'OPTIONS.CFG').write_bytes(bytes.fromhex('01000100020000000000'))
    (place / 'script.txt').write_text(beginning() + script)
    words = [exe, '--headless', '--engine', engine]
    if menu:
        shutil.copy(exe, place)
        (place / 'menu.txt').write_text(menu)
        (place / 'second-harvest.cfg').write_text('v1.0 = %s\nengine = %s\nfull screen = off\n%s' % (
            launcher.GAME, engine, '' if name.endswith('-menu') else 'questions = off\n'))
        words = [*xvfb.ON, place / 'dune2', '--rehearse', 'menu.txt']
    else:
        words += ['--game', launcher.GAME]
    done = run(*words, '--virtual-clock', '--clock', '1992-12-01 12:00:00', '--mute', '--script', 'script.txt',
               '--saves', 'saves', *options, cwd=place, timeout=1800)
    text = done.stdout + done.stderr
    (place / 'output.txt').write_text(text)
    facts = [dict(word.split('=') for word in line.split()[1:]) for line in re.findall('^facts .*', text, re.M)]
    return done.returncode, facts, len(re.findall('^frame ', text, re.M))


def main():
    if not (launcher.GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % launcher.GAME)
        return 77
    WORK.mkdir(parents=True, exist_ok=True)
    exe = shutil.copy(builds.launcher() / 'dune2', WORK / 'dune2')
    cases = {'asked': lambda name, engine: play(exe, name, engine, ANSWER),
             'left-out': lambda name, engine: play(exe, name, engine, START, '--no-manual-questions'),
             'held': lambda name, engine: play(exe, name, engine, START)}
    for word, lines in MENU.items() if xvfb.there() else ():
        cases[word] = lambda name, engine, lines=lines: play(exe, name, engine, START, menu=lines)
    each = [(engine, word) for engine in launcher.ENGINES for word in cases]
    ran = dict(zip(each, builds.together(
        *[lambda engine=engine, word=word: cases[word]('%s-%s' % (engine, word), engine) for engine, word in each])))
    for engine in launcher.ENGINES:
        status, facts, frames = ran[engine, 'asked']
        good = status == 0 and frames == 1 and facts[0]['asked'] == '1' and facts[-1]['asked'] == '0'
        check(good and facts[-1]['mission'] == '2', '%s asked: exit %d %s' % (engine, status, facts))
        status, facts, frames = ran[engine, 'held']
        check(status != 0 and frames == 0, 'rejection: %s goes on without an answer: exit %d %s' % (engine, status, facts))
        for word in list(cases)[1:2] + list(cases)[3:]:
            status, facts, frames = ran[engine, word]
            good = status == 0 and frames == 1 and len(facts) == 2 and all(f['asked'] == '0' for f in facts)
            check(good and facts[-1]['mission'] == '2', '%s %s: exit %d %s' % (engine, word, status, facts))
        for word in list(cases)[3:]:
            kept = (WORK / ('%s-%s' % (engine, word)) / 'second-harvest.cfg').read_text()
            check('questions = off\n' in kept and 'engine = %s\n' % engine in kept, '%s %s: remembered %s' % (engine, word, kept))
        print('%s: asked and answered; left out with the option; held by the question without it; %s' % (
            engine, 'the switch of the menu' if len(cases) > 3 else 'NOT RUN: the menu (no Xvfb)'))
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
