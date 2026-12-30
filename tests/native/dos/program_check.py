#!/usr/bin/env python3
"""Link the translated game with the library and the host, and start it.

  PORT_LOWER=<folder of the translator> python3 tests/native/dos/program_check.py

Translates src/dune2 with adaptations.json, builds the program twice (RelWithDebInfo, and
with AddressSanitizer and UBSan in reporting mode) and runs a script without
window on a copy of the game's files: title, menu, House Atreides, briefing,
first mission, a unit and the yard chosen, ten minutes of play without an
order, the options menu.
  - both programs end with status 0 and draw the same frames, all different;
  - the sanitizers report nothing but KNOWN and unaligned access.
The frames are not compared with the original's.
Rejection: without adaptation L1 the program does not end with status 0.
"""
import os
import re
import shutil
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import adaptations_check as adaptations  # noqa: E402
from adaptations_check import HOST, ROOT, check, failures, run  # noqa: E402

WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/program'))
adaptations.WORK = WORK / 'translation'
GAME = ROOT / 'binaries/game-v1.0'
SCRIPT = """wait 12\nkey Escape\nwait 6\nclick 140 155\nwait 15\nclick 60 90\nwait 15
key Escape\nwait 15\nclick 183 180\nwait 20\nframe 1.ppm\nkey Escape\nwait 10\nframe 2.ppm
click 160 180\nwait 20\nframe 3.ppm\nkey Escape\nwait 30\nclick 200 180\nwait 25\nframe 4.ppm
click 100 100\nwait 40\nframe 5.ppm
click 285 105\nwait 30\nclick 124 118\nwait 3\nclick 275 100\nwait 60\nframe 6.ppm
wait 600\nkey F2\nwait 5\nframe 7.ppm\nquit\n"""
# Reads beside an object that have no effect, by file of the game or library.
OPTIONS = []        # for cmake; program_v107_check.py sets it
KNOWN = set()       # none left: P1 and S1 in adaptations.json


def build(tree, name, sanitize):
    out = WORK / name
    made = run('cmake', '-S', HOST, '-B', out, '-G', 'Ninja', '-DSANITIZE=' + sanitize, *OPTIONS,
               '-DDUNE2_TRANSLATED=%s' % (tree / 'build/port/v100'),
               '-DDUNE2_LOWER_INCLUDE=%s' % (tree / 'src/native/dos/include'))
    made = made if made.returncode else run('cmake', '--build', out, '--target', 'dune2')
    if made.returncode:
        sys.exit('FAIL: %s does not build\n%s' % (name, (made.stdout + made.stderr)[-3000:]))
    return out / 'dune2'


def play(program, name):
    place = WORK / ('run-' + name)
    shutil.rmtree(place, ignore_errors=True)
    place.mkdir()
    (place / 'script.txt').write_text(SCRIPT)
    shutil.copytree(GAME, place / 'game')      # with DUNE2.EXE: startup.c looks for it
    done = run(program, '--headless', '--virtual-clock', '--script', 'script.txt', '--saves', 'saves', 'game',
               cwd=place, timeout=600,
               env=dict(os.environ, ASAN_OPTIONS='halt_on_error=0:detect_leaks=0'))
    text = done.stdout + done.stderr
    (place / 'output.txt').write_text(text)
    return done.returncode, re.findall(r'^frame .*', text, re.M), text


def both(tree, count):
    """Build both programs, run the script in each and compare: status 0, the
    same `count` frames, all different, and no report of the sanitizers but
    the KNOWN ones."""
    results = {}
    for name, sanitize in (('plain', 'OFF'), ('sanitized', 'REPORT')):
        status, frames, text = results[name] = play(build(tree, name, sanitize), name)
        check(status == 0, '%s: exit %d' % (name, status))
        pictures = {re.search(r'pixels (\S+)', line).group(1) for line in frames}
        check(len(frames) == len(pictures) == count, '%s: %d frames, %d different' % (name, len(frames), len(pictures)))
        print('%s: exit %d, %d frames, %d different' % (name, status, len(frames), len(pictures)))
    check(results['plain'][1] == results['sanitized'][1], 'the two programs draw different frames')
    text = results['sanitized'][2]
    found = {(Path(f).name, function) for f, function in
             re.findall(r'^SUMMARY: AddressSanitizer: \S+ (\S+?):\d+\S* in (\w+)', text, re.M)}
    check(len(re.findall('^SUMMARY', text, re.M)) == 0 or found, 'a report that is not understood')
    check(found <= KNOWN, 'AddressSanitizer: %s' % sorted(found - KNOWN))
    undefined = [line for line in re.findall(r'.*runtime error.*', text) if 'misaligned address' not in line]
    check(not undefined, 'UBSan: %s' % undefined[:5])
    print('sanitizers: %d known places, %d others; %d places of unaligned access' % (
        len(found & KNOWN), len(found - KNOWN) + len(undefined), len(re.findall('misaligned address', text))))


def main():
    if not (GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % GAME)
        return 77
    source = adaptations.translator()
    tree = adaptations.prepare(source)
    adaptations.check_translation(tree, adaptations.config())
    both(tree, 7)

    broken = tree / 'build/port/v100/game/ini.c'
    good = broken.read_text(encoding='latin-1')
    bad, count = re.subn(r'while \(\(?\*text\)? && ', 'while (1 && ', good)
    check(count == 1, 'rejection: L1 not found in the translation')
    broken.write_text(bad, encoding='latin-1')
    status = play(build(tree, 'plain', 'OFF'), 'rejection')[0]
    broken.write_text(good, encoding='latin-1')
    check(status != 0, 'rejection: without L1 the program still ends with 0')
    print('rejection: without adaptation L1 exit %d' % status)
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
