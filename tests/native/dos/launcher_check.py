#!/usr/bin/env python3
"""The translated program inside the launcher: engines classic100 and classic107.

  python3 tests/native/dos/launcher_check.py

Takes both versions as programs of their own, as program_check.py builds them,
and the one executable of src/native from builds.py, which makes what is not
there yet. What does not depend on another runs side by side. Then:
  names    no external name of one engine is known to the other or to the
           launcher, except its entry and that of the battle behind the menu;
           the engine asks the outside for nothing that the launcher or the
           other engine defines
  layout   by the map of the linker all changeable data of an engine, and
           nothing else, lies between its fences (host/embed.c), but for the
           two files that stand behind them
  frames   the script of program_check.py with a frame of the title menu:
           classic100, classic107, classic100 again and classic107 again in one run of
           the launcher, from a linked folder of v1.0 only, draw what the
           standalone programs draw from the folders of v1.0 and v1.07; and
           after the program's own exit from its menu another run is the same
  saves    a game saved in the first mission is the standalone program's, byte
           for byte, in a folder for the engine, and loads to the same picture
  plus     --engine classic107plus: with the debugger, both its words reach
           their switches in the engine, and with classic107 neither; in a
           mission of ours a reinforcement with a + comes twice with
           classic107plus and once with classic107, as with the standalone
           program of v1.07; it plays from its own corrected files; a game
           saved with it lies in saves/classic107plus, and saves/classic107
           stays as it was
  folder   without a folder, with a wrong one and with a changed archive no
           engine starts and the reason is said; a linked folder is remembered;
           nothing is written into it; lines of the settings that the program
           does not know do no harm, among them old names of the engines
  renamed  saves/stock100 and saves/stock107, the names before 2026-12-29, become
           saves/classic100 and saves/classic107 once, and their game loads; not
           over a folder that is there, and never those of the first port, which
           keeps stock100/, stock100.cfg and stock100.hof beside its program
  menu     --rehearse, in a hidden window under Xvfb: every page of the menu,
           with the folder refused and then dropped, the question about the full
           screen, the switches, Enhanced and all versions played; the battle moves behind
           it, and what was chosen is remembered and holds at the next start
  window   under Xvfb with the real clock and no sound device: the first start
           asks for the folder, refuses a wrong one, takes the right one from the
           clipboard and again from a file dropped on the window; the question
           about the full screen comes once and is answered with a real one; both
           engines run from the menu, one of them twice, and the menu is back
           after each, as it was; F11 leaves the full screen and enters it
Rejections: an object with its names left global; an engine held against the
fences of the other; classic107 with the library of v1.0; another frame.
Without the folder of v1.07 (make original) it ends
with 77; without Xvfb and xdotool the part window is left out and said so.
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.dont_write_bytecode = True
import builds  # noqa: E402
import program_check as program  # noqa: E402
import save_dos_check  # noqa: E402
import xvfb  # noqa: E402
from adaptations_check import ROOT, check, failures, run  # noqa: E402

WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/launcher'))
GAME, GAME107 = program.GAME, ROOT / 'build/dune2/v107-files/game'
ENGINES = {'classic100': 'v100', 'classic107': 'v107'}
SCRIPT = program.SCRIPT.replace('wait 12\nkey Escape\nwait 6\n', 'wait 12\nkey Escape\nwait 6\nframe 0.ppm\n')
# The entry Exit Game of the title menu; the program ends by itself.
LEAVE = 'wait 12\nkey Escape\nwait 6\nframe 0.ppm\nclick 130 177\n'
# The title menu has a line for loading once there is a saved game.
LOAD = 'wait 12\nkey Escape\nwait 6\nclick 137 171\nwait 5\nclick 160 82\nwait 3\nframe loaded.ppm\nquit\n'
VERIFY = 'wait 12\nkey Escape\nwait 4\nframe title.ppm\nquit\n'
# The same title, for the runs on the real clock: ten seconds less of the introduction.
TITLE = 'wait 2\nkey Escape\nwait 4\nframe title.ppm\nquit\n'


# ---- Names and layout; windows_launcher_check.py uses these too ----

def objects(link_map):
    """{group: [names of object files]} of the map: an engine, or launcher."""
    groups = {name: [] for name in ENGINES}
    groups['launcher'] = []
    for line in dict.fromkeys(re.findall(r'^LOAD (.*\.o(?:bj)?)\s*$', link_map, re.M)):
        engine = re.search(r'CMakeFiles/(classic\d+)_\w+\.dir/', line)
        if engine:
            groups[engine.group(1)].append(line)
        elif 'CMakeFiles' in line:
            groups['launcher'].append(line)
    return groups


def symbols(nm, build, files):
    """(defined, undefined) external names of files."""
    defined, undefined = set(), set()
    for i in range(0, len(files), 100):
        text = subprocess.run([nm, '-g', '-P', *files[i:i + 100]], cwd=build, capture_output=True, text=True,
                              check=True).stdout
        for line in text.splitlines():
            words = line.split()
            if len(words) > 1 and len(words[1]) == 1:
                (undefined if words[1] in 'Uw' else defined).add(words[0])
    return defined, undefined - defined


def names(sides):
    """What is wrong with the names. sides: {group: (defined, undefined)}"""
    wrong = []
    for engine in ENGINES:
        defined, undefined = sides[engine]
        for name in defined:
            if not re.sub(r'^\.(refptr|weak)\.', '', name).startswith(engine + '_'):
                wrong.append('%s: %s has no prefix' % (engine, name))
        for other, (theirs, wanted) in sides.items():
            if other == engine:
                continue
            seen = wanted & defined - {engine + '_host_play', engine + '_host_backdrop'}
            wrong += ['%s uses %s' % (other, name) for name in seen]
            wrong += ['%s and %s define %s' % (engine, other, name) for name in defined & theirs]
            wrong += ['%s uses %s of %s' % (engine, name, other) for name in undefined & theirs]
    return wrong


def sections(link_map):
    """[(section, address, size, file)] of the changeable data in the map."""
    text = link_map[link_map.index('Linker script and memory map'):]
    text = re.sub(r'\n +(0x[0-9a-f]+ +0x)', r' \1', text)      # a long name has its numbers on the next line
    found = re.findall(r'^ (\.t?data\S*|\.t?bss\S*|COMMON)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$', text, re.M)
    return [(s, int(a, 16), int(n, 16), f.strip()) for s, a, n, f in found
            if int(n, 16) and not s.startswith('.data.rel.ro')]


def layout(link_map, engine, fence=None):
    """What of an engine's data lies outside its fences, or of others inside."""
    parts = sections(link_map)
    fence, wrong = fence or engine, []
    marks = {}
    for kind in 'data', 'bss':
        for end in 'begin', 'end':
            here = [(a, n) for s, a, n, f in parts if s.startswith('.' + kind) and '%s_%s.dir' % (fence, end) in f]
            if len(here) != 1:
                return ['no fence %s %s' % (kind, end)]
            marks[kind, end] = here[0][0]
    count = 0
    for section, address, size, name in parts:
        own = '/%s_' % engine in '/' + name.replace('CMakeFiles', '') and not re.search(r'/(embed|backdrop|fence)\.c', name)
        inside = any(marks[kind, 'begin'] < address < marks[kind, 'end'] for kind in ('data', 'bss'))
        if own != inside and 'fence.c' not in name and '_end.dir' not in name:
            wrong.append('%s of %s at %x' % (section, name, address))
        count += own
    return wrong if count > 100 else ['only %d parts of %s in the map' % (count, engine)]


# ---- Playing ----

def play(exe, place, script, *options, game=None, timeout=1800):
    """(status, frames, the whole output)"""
    shutil.rmtree(place, ignore_errors=True)
    place.mkdir(parents=True)
    (place / 'script.txt').write_text(script)
    done = run(exe, '--headless', '--virtual-clock', '--script', 'script.txt', '--saves', 'saves', *options,
               cwd=place, timeout=timeout)
    text = (done.stdout + done.stderr).replace('\r', '')
    (place / 'output.txt').write_text(text)
    return done.returncode, re.findall(r'^frame .*', text, re.M), text


def digests(folder):
    return {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(folder.iterdir())}


def check_translations():
    """What the translator counted; every file it wrote is compiled in the builds."""
    for version in ENGINES.values():
        total = builds.report(builds.translated(version))
        config = json.loads((ROOT / builds.CONFIG[version]).read_text())
        wrong = {key: total[key] for key in ('functions_error', 'errors', 'failed') if total[key]}
        check(not wrong, 'the translation of %s: %s' % (version, wrong))
        check(total['adaptations'] == len(config['adaptations']) and
              total['functions_omitted'] == sum(map(len, config['omit'].values())),
              'the translation of %s: %d adaptations, %d functions left out' % (
                  version, total['adaptations'], total['functions_omitted']))


def check_build(exe, nm='nm'):
    link_map = (exe.parent / 'dune2.map').read_text(errors='replace')
    groups = objects(link_map)
    groups['launcher'] += ['lib%s.a' % name for name in ('dune_core', 'dune_files', 'enhanced_play', 'enhanced_view', 'enhanced_rules')]
    first = [line for line in link_map.splitlines() if re.search(r'\b(first|classic)/\w+\.c|assets/|blaster|libopl3', line)]
    check(not first, 'something of the first port is linked: %s' % first[:3])
    sides = {group: symbols(nm, exe.parent, files) for group, files in groups.items()}
    wrong = names(sides)
    check(not wrong, 'names: %d, %s' % (len(wrong), wrong[:5]))
    for engine in ENGINES:
        wrong = layout(link_map, engine)
        check(not wrong, 'layout of %s: %d, %s' % (engine, len(wrong), wrong[:5]))
        other = [e for e in ENGINES if e != engine][0]
        check(layout(link_map, engine, other), 'rejection: %s fits between the fences of %s' % (engine, other))
    # An object of the first pass, which has the names as they are written.
    plain = [p.relative_to(exe.parent).as_posix()
             for p in (exe.parent / 'CMakeFiles/classic100_first_code.dir').rglob('unitpool.c.o*')]
    defined, undefined = symbols(nm, exe.parent, plain)
    left = dict(sides, classic100=(sides['classic100'][0] | defined, sides['classic100'][1] | undefined))
    check(plain and any('unit_' in w for w in names(left)), 'rejection: names left global are not noticed')
    print('names: %s; one entry each; %d parts of data between the fences' % (
        ', '.join('%s %d' % (e, len(sides[e][0])) for e in ENGINES),
        sum('/CMakeFiles/classic1' in '/' + f for _, _, _, f in sections(link_map))))


ORDER = ('classic100', 'classic107', 'classic100', 'classic107')


def frames_jobs(exe, alone, wrong):
    """{name: job}: the runs that check_frames compares, all independent."""
    jobs = {'launcher': lambda: play(exe, WORK / 'run-launcher', SCRIPT, '--game', GAME,
                                     *[word for e in ORDER for word in ('--engine', e)])}
    for engine, game in ('classic100', GAME), ('classic107', GAME107):
        jobs[engine] = lambda engine=engine, game=game: play(alone[engine], WORK / ('run-alone-' + engine), SCRIPT, game)
    jobs['wrong'] = lambda: play(wrong, WORK / 'run-wrong', SCRIPT, '--game', GAME, '--engine', 'classic107')
    jobs['leave'] = lambda: play(exe, WORK / 'run-leave', LEAVE, '--game', GAME, *['--engine', 'classic100'] * 3,
                                 '--engine', 'classic107')
    return jobs


def check_frames(ran):
    expected = {}
    for engine in ENGINES:
        status, frames, text = ran[engine]
        check(status == 0 and len(frames) == 8, '%s alone: exit %d, %d frames' % (engine, status, len(frames)))
        expected[engine] = frames
    check(expected['classic100'] != expected['classic107'], 'the two versions draw the same')
    status, frames, text = ran['launcher']
    check(status == 0, 'launcher: exit %d\n%s' % (status, text[-1000:]))
    wanted = [frame for e in ORDER for frame in expected[e]]
    check(frames == wanted, 'the launcher draws\n%s\nand the programs\n%s' % ('\n'.join(frames), '\n'.join(wanted)))
    check(frames != wanted[8:] + wanted[:8], 'rejection: another order of the versions is not noticed')
    print('frames: %s in one run, %d frames as the standalone programs' % (', '.join(ORDER), len(frames)))
    status, frames, text = ran['leave']
    first = [expected[e][0] for e in ('classic100',) * 3 + ('classic107',)]
    check(status == 0 and frames == first, 'after Exit Game: exit %d\n%s' % (status, text[-1000:]))
    print('Exit Game: %d times back in the launcher, the next title as the first' % len(frames))
    status, frames, text = ran['wrong']
    check(status != 0 or frames != expected['classic107'], 'rejection: classic107 with the library of v1.0 is not noticed')
    print('rejection: classic107 with the library of v1.0: exit %d, %d frames' % (status, len(frames)))


def check_saves(exe, alone):
    def side(name, start, folder):
        place = WORK / ('run-save-' + name)
        status, frames, text = play(start[0], place, save_dos_check.START + save_dos_check.SAVE, *start[1:])
        kept = sorted((place / folder).iterdir())
        check(status == 0 and any(p.name == '_SAVE000.DAT' for p in kept), '%s saves: exit %d, %s\n%s' % (
            name, status, [p.name for p in kept], text[-500:]))
        files = {p.name: p.read_bytes() for p in kept}
        (place / 'script.txt').write_text(LOAD)
        done = run(start[0], '--headless', '--virtual-clock', '--script', 'script.txt', '--saves', 'saves', *start[1:],
                   cwd=place, timeout=900)
        frames = re.findall('^frame .*', done.stdout, re.M)
        check(done.returncode == 0 and len(frames) == 1, '%s loads: exit %d\n%s' % (name, done.returncode, done.stdout))
        return files, frames

    results = builds.together(
        lambda: side('alone', [alone['classic100'], GAME], 'saves'),
        lambda: side('launcher', [exe, '--game', GAME, '--engine', 'classic100'], 'saves/classic100'))
    check(results[0] == results[1], 'the saved games or what they load to differ')
    print('saves: %s as the standalone program, and loaded to the same picture' % ', '.join(sorted(results[1][0])))
    return results[1]


def check_renamed(exe, saved):
    """Folders of the names before 2026-12-29. saved: files and the picture that they load to"""
    files, loaded = saved
    app = WORK / 'renamed'

    def start(saves, *old, script='wait 2\nquit\n', engine='classic100', default=False):
        """The folders under saves after one start, and its frames."""
        shutil.rmtree(app, ignore_errors=True)
        app.mkdir()
        shutil.copy(exe, app)
        for name in old:
            (app / name).parent.mkdir(parents=True, exist_ok=True)
            if name.endswith('/'):
                (app / name).mkdir()
                for file, data in files.items():
                    (app / name / file).write_bytes(data)
            else:
                (app / name).write_bytes(b'')
        (app / 'script.txt').write_text(script)
        done = run(app / 'dune2', '--headless', '--virtual-clock', '--script', 'script.txt', '--game', GAME,
                   '--engine', engine, *([] if default else ['--saves', saves]), cwd=app, timeout=900)
        check(done.returncode == 0, 'renamed: exit %d\n%s' % (done.returncode, done.stdout + done.stderr))
        return ({p.name: sorted(f.name for f in p.iterdir()) for p in (app / saves).iterdir() if p.is_dir()},
                re.findall('^frame .*', done.stdout, re.M), done.stdout)

    all_of_it = sorted(files)
    for default in False, True:
        there, frames, text = start('saves', 'saves/stock100/', 'saves/stock107/', script=LOAD, default=default)
        check(there == {'classic100': all_of_it, 'classic107': all_of_it} and frames == loaded and
              text.count(' is now classic') == 2, 'renamed: %s\n%s' % (there, text))
    there, frames, _ = start('saves', 'saves/stock100/', 'saves/classic100/x', script=LOAD)
    check(there == {'stock100': all_of_it, 'classic100': ['x']} and frames != loaded,
          'renamed: over a folder that was there, %s' % there)
    # The first port beside the program, with --saves naming that folder, and in another place.
    for saves, old in (('.', ['stock100/']), ('../renamed/', ['stock100/']), ('old', ['old/stock100/', 'old/stock100.cfg']),
                       ('old', ['old/stock100/', 'old/stock100.hof']), ('saves', ['stock100/'])):
        there, frames, _ = start(saves, *old, script=LOAD)
        kept = app / old[0]
        check(not there.get('classic100') and frames != loaded and sorted(p.name for p in kept.iterdir()) == all_of_it,
              'renamed: the games of the first port are offered with --saves %s: %s' % (saves, there))
    print('renamed: two folders once, and their game loads; none over another, none of the first port')


# 1.0.7+ through the launcher; the rules and switches themselves are classic107plus_check.py's.

def check_plus_words(exe):
    functions = ('dos_repeat_reinforcements', 'dos_stop_decay_on_slabs')
    for engine, wanted in (('classic107plus', set(functions)), ('classic107', set())):
        place = WORK / ('plus-words-' + engine)
        shutil.rmtree(place, ignore_errors=True)
        place.mkdir()
        (place / 'script.txt').write_text('quit\n')
        debugger = ['gdb', '-batch', '-nx']
        for function in functions:
            debugger += ['-ex', 'break classic107_' + function]
        done = run(*debugger, '-ex', 'run', '-ex', 'continue', '-ex', 'continue', '--args', exe, '--headless', '--virtual-clock',
                   '--mute', '--script', 'script.txt', '--saves', 'saves', '--game', GAME, '--engine', engine, cwd=place,
                   timeout=900)
        hit = set(re.findall(r'^Breakpoint \d+, (?:0x\w+ in )?classic107_(\w+)', done.stdout, re.M))
        check(done.stdout.count('Breakpoint 1 at') == done.stdout.count('Breakpoint 2 at') == 1 and
              'exited' in done.stdout and hit == wanted, '%s: the words reach %s\n%s' % (engine, hit, done.stdout[-600:]))
    print('plus: both words reach the engine, with classic107 neither')


def check_plus_quads(exe, alone):
    """The Quads of the player after 100 s and after 175 s; see program() there."""
    import classic107plus_check as plus
    script = plus.mission_script() + 'wait 100\nfacts\nwait 75\nfacts\nquit\n'

    def side(name, words, folder):
        place = WORK / ('plus-' + name)
        shutil.rmtree(place, ignore_errors=True)
        (place / folder).mkdir(parents=True)
        (place / folder / 'SCENA001.INI').write_bytes(plus.SCENARIO.replace('\n', '\r\n').encode())
        (place / folder / 'OPTIONS.CFG').write_bytes(bytes.fromhex('01000100020000000000'))
        (place / 'script.txt').write_text(script)
        done = run(words[0], '--headless', '--virtual-clock', '--clock', '1992-12-01 12:00:00', '--mute', '--script',
                   'script.txt', '--saves', 'saves', *words[1:], *([GAME107] if name == 'alone' else []), cwd=place,
                   timeout=1800)
        facts = re.findall(r'^facts .*?units=(\S*)', done.stdout, re.M)
        check(done.returncode == 0, 'plus, %s: exit %d\n%s' % (name, done.returncode, (done.stdout + done.stderr)[-600:]))
        return name, [sum(int(n) for kind, n in re.findall(r'\b(\d+):(\d+)', units) if kind == '15') for units in facts]

    quads = dict(builds.together(
        lambda: side('alone', [alone['classic107']], 'saves'),
        lambda: side('classic107', [exe, '--game', GAME, '--engine', 'classic107'], 'saves/classic107'),
        lambda: side('classic107plus', [exe, '--game', GAME, '--engine', 'classic107plus'], 'saves/classic107plus')))
    check(quads == {'alone': [1, 1], 'classic107': [1, 1], 'classic107plus': [2, 3]}, 'plus: Quads %s' % quads)
    print('plus: Quads %s' % quads)


def check_plus_saves(exe):
    """A game saved with each, one after the other in one folder."""
    place, kept = WORK / 'plus-saves', {}
    shutil.rmtree(place, ignore_errors=True)
    place.mkdir()
    (place / 'script.txt').write_text(save_dos_check.START + save_dos_check.SAVE)
    for engine in 'classic107', 'classic107plus':
        done = run(exe, '--headless', '--virtual-clock', '--script', 'script.txt', '--saves', 'saves', '--game', GAME,
                   '--engine', engine, cwd=place, timeout=900)
        kept[engine] = {str(p.relative_to(place / 'saves')): p.stat().st_mtime_ns for p in (place / 'saves').rglob('_SAVE*')}
        check(done.returncode == 0, 'plus, saves of %s: exit %d' % (engine, done.returncode))
    before, after = kept['classic107'], kept['classic107plus']
    check(list(before) == ['classic107/_SAVE000.DAT'] and set(after) - set(before) == {'classic107plus/_SAVE000.DAT'} and
          all(after[name] == time for name, time in before.items()), 'plus: saves %s, then %s' % (before, after))
    print('plus: its own folder of saves')


def check_folder(exe):
    before = digests(GAME)
    app = WORK / 'first'
    shutil.rmtree(app, ignore_errors=True)
    app.mkdir()
    shutil.copy(exe, app)
    copy = app / 'dune2'
    settings = app / 'second-harvest.cfg'

    def start(name, *options):
        return play(copy, WORK / 'run-folder', 'wait 2\nquit\n', '--engine', name, *options)[::2]

    status, text = start('classic100')
    check(status == 2 and 'No game folder is linked' in text, 'without a folder: exit %d, %s' % (status, text))
    status, text = start('classic100', '--link', WORK)
    check(status == 2 and 'not a folder of Dune II' in text and not settings.exists(), 'a wrong folder: %s' % text)
    changed = WORK / 'changed'
    shutil.rmtree(changed, ignore_errors=True)
    shutil.copytree(GAME, changed)
    for path in changed.iterdir():
        path.chmod(0o644)
    data = bytearray((changed / 'DUNE.PAK').read_bytes())
    data[-1] ^= 1
    (changed / 'DUNE.PAK').write_bytes(data)
    for name in ENGINES:
        status, text = start(name, '--link', changed)
        check(status == 2 and 'DUNE.PAK' in text and not settings.exists(), 'a changed archive: %s' % text)
    status, text = start('classic107', '--game', GAME)
    check(status == 0 and not settings.exists(), '--game: exit %d, %s' % (status, text))
    status, text = start('classic107', '--link', GAME)
    check(status == 0 and settings.read_text() == 'v1.0 = %s\n' % GAME.resolve(), '--link: exit %d, %s' % (status, text))
    for name in ENGINES:
        status, text = start(name)
        check(status == 0, 'the remembered folder: exit %d, %s' % (status, text))
    settings.write_text('engine = stock100\nstock107 = yes\n\nv1.0 = %s\nstock100\n' % GAME.resolve())
    for name in ENGINES:
        status, text = start(name)
        check(status == 0, 'settings with old words: exit %d, %s' % (status, text))
    status, text = start('stock100')
    check(status == 2 and 'Unknown engine: stock100. There are classic100 classic107 classic107plus enhanced\n' in text, 'an old engine: %s' % text)
    settings.write_text('v1.0 = %s\n' % (WORK / 'gone'))
    status, text = start('classic100')
    check(status == 2 and 'no such folder' in text, 'a folder that is gone: exit %d, %s' % (status, text))
    check(digests(GAME) == before, 'something was written into the folder of the game')
    print('folder: none, a wrong one and a changed archive are refused; the linked one is remembered')


# ---- The menu with a hidden window (app/rehearse.h) ----

# A picture after the fade. PICTURES are the same on every machine, but that the
# bar of the page "linked" names the folder of the game (without_bar).
MENU = """wait 30
picture asked.ppm
type {wrong}
key Enter
wait 2
picture refused.ppm
key Escape
wait 30
picture before.ppm
key Down
wait 2
picture enhanced.ppm
key Enter
key Up
key Enter
wait 2
drop {game}
wait 30
picture question.ppm
key Right
key Enter
wait 60
picture linked.ppm
window battle-1.ppm
wait 60
window battle-2.ppm
key Down
wait 2
picture ready.ppm
key Enter
wait 2
picture setup.ppm
key Right
key Enter
wait 2
picture saved.ppm
key Escape
key Up
key Enter
key Up
key Enter
key Up
key Enter
key Enter
key Enter
key Up
key Enter
key Right
key Enter
key Enter
key Right
key Enter
key Enter
key Up
key Left
key Enter
key Enter
key Left
key Up
key Enter
key Enter
key Left
key Down
key Enter
key Escape
key Enter
wait 2
picture match.ppm
key Enter
wait 30
picture back-0.ppm
key Escape
key Up
key Enter
wait 2
picture classic.ppm
key Enter
wait 30
picture back-1.ppm
key Up
key Up
key Up
key Enter
key Down
key Enter
wait 40
picture plus.ppm
window plus-window.ppm
key Up
key Enter
key Down
key Down
key Right
key Enter
key Down
wait 2
picture chosen.ppm
key Enter
wait 30
picture back-2.ppm
key Enter
wait 30
picture back-3.ppm
key Up
key Up
key Enter
key Down
key Down
wait 2
picture play-plus.ppm
key Enter
wait 30
picture back-4.ppm
key Escape
key Down
key Down
key Enter
key Left
key Enter
wait 2
picture settings.ppm
key Escape
wait 2
"""
PICTURES = ('asked', 'refused', 'before', 'enhanced', 'question', 'linked', 'ready', 'setup', 'saved', 'match', 'classic', 'plus', 'chosen', 'play-plus')
BAR = 16                        # rows of the menu at its lower edge


def without_bar(ppm):
    """A picture of the menu in the smallest scale but for its last rows."""
    head, size, most, pixels = ppm.split(b'\n', 3)
    return pixels[:-BAR * int(size.split()[0]) * 3]


AGAIN = """wait 30
picture again.ppm
key F11
wait 2
key Up
key Enter
wait 2
picture chosen-again.ppm
key Escape
key Down
key Enter
wait 2
picture match-again.ppm
key Escape
"""


def rehearse(place, exe, game, *before, script=MENU, options=(), **environment):
    """The menu with a hidden window; (status, output, pictures)."""
    place.mkdir(exist_ok=True)
    (place / 'menu.txt').write_text(script.format(game=game, wrong='nowhere/\u00e9'), encoding='utf-8')
    (place / 'script.txt').write_text(TITLE)
    done = subprocess.run([*before, exe, '--rehearse', 'menu.txt', '--script', 'script.txt', '--saves', 'saves', '--mute',
                           '--scale', '2', *options], cwd=place, capture_output=True, text=True, errors='replace',
                          timeout=1800, env=dict(os.environ, **environment))
    return done.returncode, (done.stdout + done.stderr).replace('\r', ''), {
        p.name: p.read_bytes() for p in sorted(place.glob('*.ppm'))}


def check_rehearsed(side, place, exe, game, *before, **environment):
    """MENU and then AGAIN, and whether all went as it should. The output and the pictures."""
    shutil.rmtree(place / 'saves', ignore_errors=True)
    status, text, pictures = rehearse(place, exe, game, *before, **environment)
    frames = [line.split() for line in text.splitlines() if line.startswith('frame ')]
    check(status == 0 and len(frames) == 4, 'menu, %s: exit %d, %d titles\n%s' % (side, status, len(frames), text[-1500:]))
    picture = lambda name: pictures.get(name + '.ppm')
    check(None not in map(picture, PICTURES) and len(set(map(picture, PICTURES))) == len(PICTURES),
          'menu, %s: the pages do not differ' % side)
    check('Harkonnen with 1 against 1, easy, Four Corners, 1000 credits, explored map grey, no sandworms\n' in text, 'menu, %s: Enhanced plays another match\n%s' % (side, text[-1500:]))
    check(text.count('the window is off by') == 4, 'menu, %s: Enhanced was not in the window\n%s' % (side, text[-1500:]))
    for name, same in ('back-0', 'match'), ('back-1', 'classic'), ('back-2', 'chosen'), ('back-3', 'chosen'), ('back-4', 'play-plus'):
        check(picture(name) == picture(same), 'menu, %s: %s is not %s' % (side, name, same))
    played = sorted(p.name for p in (place / 'saves').iterdir()) if (place / 'saves').is_dir() else []
    check(played == ['classic100', 'classic107', 'classic107plus'], 'menu, %s: played %s' % (side, played))
    # The same pixels of the menu, and of the field others.
    one, two = picture('battle-1') or b'', picture('battle-2') or b''
    moved = sum(one[i:i + 3] != two[i:i + 3] for i in range(15, len(one), 3)) / max(1, len(one) / 3)
    check(len(one) == len(two) > 700000 and .05 < moved < .99, 'menu, %s: %.2f of the battle has moved' % (side, moved))
    check(re.findall('^full screen: .*', text, re.M) == ['full screen: on'], 'menu, %s: the screen\n%s' % (side, text))
    settings = (place / 'second-harvest.cfg').read_text(encoding='utf-8').splitlines()
    check(len(settings) == 13 and settings[0].startswith('v1.0 = ') and
          settings[1:] == ['engine = classic107plus', 'questions = off', 'full screen = on', 'landscape = four-corners', 'house = harkonnen',
                           'opponents = 2', 'credits = 1000', 'explored = grey', 'sandworms = off',
                           'opponent 1 difficulty = easy', 'opponent 2 difficulty = easy', 'opponent 2 team = 1'],
          'menu, %s: remembered %s' % (side, settings))
    status, more, after = rehearse(place, exe, game, *before, script=AGAIN, **environment)
    check(status == 0 and re.findall('^full screen: .*', more, re.M) == ['full screen: on', 'full screen: off'],
          'menu, %s: the next start: exit %d\n%s' % (side, status, more))
    # The top page and not the question; what was chosen holds; F11 is not remembered.
    check(after.get('again.ppm') == pictures.get('linked.ppm'), 'menu, %s: the next start has another first page' % side)
    check(after.get('chosen-again.ppm') == pictures.get('play-plus.ppm'), 'menu, %s: the choices are forgotten' % side)
    check(after.get('match-again.ppm') == pictures.get('match.ppm'), 'menu, %s: the match is forgotten' % side)
    check((place / 'second-harvest.cfg').read_text(encoding='utf-8').splitlines() == settings, 'menu, %s: F11 is remembered' % side)
    print('menu, %s: every page, folder refused and dropped, 4 runs of Classic and one of Enhanced and back, titles %s; '
          '%.0f%% of the window moves; the choices hold at the next start' % (
              side, ' '.join(f[f.index('pixels') + 1] for f in frames), 100 * moved))
    return text + more, pictures


def check_menu(exe):
    place = WORK / 'menu'
    shutil.rmtree(place, ignore_errors=True)
    place.mkdir()
    shutil.copy(exe, place)
    (place / 'game').symlink_to(GAME)
    check_rehearsed('Linux', place, place / 'dune2', 'game', *xvfb.ON)


# ---- The window ----

def inside():
    """Under Xvfb: argv[2] is the executable in a folder without settings."""
    exe = Path(sys.argv[2])
    place = WORK / 'run-window'
    shutil.rmtree(place, ignore_errors=True)
    place.mkdir()
    (place / 'script.txt').write_text(TITLE)
    log = open(place / 'output.txt', 'w+')
    child = subprocess.Popen([exe, '--script', 'script.txt', '--saves', 'saves', '--no-battle'], cwd=place, stdout=log, stderr=log,
                             env=dict(os.environ, ALSOFT_DRIVERS='null'))

    def picture(name):
        subprocess.run(['import', '-window', 'root', place / (name + '.ppm')], check=True)
        return (place / (name + '.ppm')).read_bytes()

    def settled():
        """The picture when it has something in it and has stopped changing."""
        end, last = time.time() + 20, b''
        while time.time() < end:
            now = picture('settled')
            if now == last and len({now[i:i + 3] for i in range(15, len(now), 3)}) > 3:
                break
            last = now
            time.sleep(.2)
        return now

    def key(*names):
        # Of a queue: the window takes them in this order, however late.
        subprocess.run(['xdotool', 'key', '--delay', '50', *names], check=True)
        time.sleep(.1)

    def wait(condition, what, seconds=90):
        end = time.time() + seconds
        while time.time() < end:
            if child.poll() is not None:
                break
            if condition():
                return True
            time.sleep(.1)
        check(False, 'window: %s; the program %s' % (what, 'runs' if child.poll() is None else 'has ended'))
        return False

    def output():
        return (place / 'output.txt').read_text()

    try:
        settings = exe.parent / 'second-harvest.cfg'
        found = wait(lambda: subprocess.run(['xdotool', 'search', '--name', 'Dune II', 'windowfocus'],
                                            capture_output=True).returncode == 0, 'no window')
        first = settled()
        subprocess.run(['xdotool', 'type', '--delay', '12', str(WORK / 'nowhere')], check=True)
        typed = settled()
        key('Return')
        said = settled()
        check(child.poll() is None and not settings.exists(), 'window: a wrong folder was taken')
        check(first != typed != said != first, 'window: nothing is said about a wrong folder')
        key(*['BackSpace'] * len(str(WORK / 'nowhere')))
        # From other programs: the clipboard, then a dropped file.
        window = subprocess.run(['xdotool', 'search', '--name', 'Dune II'], capture_output=True,
                                text=True).stdout.split()[-1]
        offer = Path(__file__).with_name('x_offer.py')
        done = subprocess.run([sys.executable, offer, 'paste', window, str(GAME)])
        check(done.returncode == 0, 'window: the clipboard was not read')
        key('Return')
        found and wait(settings.exists, 'the folder from the clipboard was not taken')
        kept = settings.read_text()
        settings.unlink()
        link = place / 'Spiel \u00e9'
        link.symlink_to(GAME)
        done = subprocess.run([sys.executable, offer, 'drop', window, str(link / 'DUNE.PAK')])
        check(done.returncode == 0, 'window: the dropped file was not read')
        wait(settings.exists, 'the dropped folder was not taken')
        check(settings.read_text() == kept, 'window: the dropped folder is remembered as another')
        settled()

        def size():
            text = subprocess.run(['xdotool', 'getwindowgeometry', window], capture_output=True, text=True).stdout
            return tuple(map(int, re.search(r'Geometry: (\d+)x(\d+)', text).groups()))

        small = size()
        key('Return')               # the question: full screen
        wait(lambda: size() == (1300, 900), 'no full screen after the question: %s' % (size(),), 10)
        check(settings.read_text() == kept + 'full screen = on\n', 'window: remembered %s' % settings.read_text())
        key('Return')               # Classic, and there on PLAY
        menu = settled()
        for number, keys in enumerate((['Return'], ['Return'], ['Up'] * 3 + ['Return'] + ['Down'] * 3 + ['Return'])):
            key(*keys)
            wait(lambda: len(re.findall('^frame', output(), re.M)) == number + 1, 'engine %d does not get to its title'
                 % number)
            if number == 2:         # 1.0.0 again, for the same picture
                settled()           # the menu, not the last picture of the engine
                time.sleep(1)
                key(*['Up'] * 4, 'Return', *['Down'] * 4)
                check(settings.read_text() == kept + 'engine = classic100\nfull screen = on\n',
                      'window: remembered %s' % settings.read_text())
            # The menu has a fade of a quarter of a second.
            wait(lambda: picture('back-%d' % number) == menu, 'the menu is not back after engine %d' % number, 20)
        key('F11')
        wait(lambda: size() == small, 'F11 does not leave the full screen: %s, before %s' % (size(), small), 10)
        key('F11')
        wait(lambda: size() == (1300, 900), 'F11 does not enter the full screen: %s' % (size(),), 10)
        key('Escape', 'Escape')
        end = time.time() + 20
        while child.poll() is None and time.time() < end:
            time.sleep(.2)
        check(child.poll() == 0, 'window: exit %s' % child.poll())
        pixels = re.findall(r'^frame .* pixels (\S+)', output(), re.M)
        print('window: first start, wrong folder, folder pasted and dropped, full screen, %d engines from the menu and back; titles %s' % (
            len(pixels), ' '.join(pixels)))
        # A picture on the real clock may be another step of its blinking.
        check(len(pixels) == 3, 'window: %d titles' % len(pixels))
    finally:
        if child.poll() is None:
            child.kill()
    return 1 if failures else 0


def check_window(exe):
    app = WORK / 'window'
    app.mkdir()
    shutil.copy(exe, app)
    done = subprocess.run([*xvfb.ON, '1300x900', sys.executable, __file__, '--inside', app / 'dune2'],
                          capture_output=True, text=True, timeout=900)
    print((done.stdout + done.stderr).rstrip())
    check(done.returncode == 0, 'window: status %d' % done.returncode)


def main():
    if len(sys.argv) > 2 and sys.argv[1] == '--inside':
        return inside()
    for game in GAME, GAME107:
        if not (game / 'DUNE.PAK').is_file():
            print('NOT RUN: no game files in %s' % game)
            return 77
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    out, wrong, first, second = builds.together(
        builds.launcher, lambda: builds.launcher('wrong-library', '-DCLASSIC107_LIBRARY=v100'),
        lambda: builds.alone('v100'), lambda: builds.alone('v107'))
    alone = {'classic100': first, 'classic107': second}
    check_translations()
    exe = shutil.copy(out / 'dune2', WORK / 'dune2')    # what plays stays, also when another check builds
    jobs = frames_jobs(exe, alone, wrong / 'dune2')
    # The longest first, and those that wait on the real clock with them.
    if all(shutil.which(tool) for tool in ('Xvfb', 'xdotool', 'import')):
        jobs.update(window=lambda: check_window(exe), menu=lambda: check_menu(exe))
    else:
        print('NOT RUN: the menu and the window (Xvfb, xdotool or import is missing)')
    jobs.update(saves=lambda: check_renamed(exe, check_saves(exe, alone)), quads=lambda: check_plus_quads(exe, alone),
                kept=lambda: check_plus_saves(exe), words=lambda: check_plus_words(exe), folder=lambda: check_folder(exe),
                build=lambda: check_build(out / 'dune2'))
    names = sorted(jobs, key=lambda name: name not in ('launcher', 'window', 'menu'))
    check_frames(dict(zip(names, builds.together(*[jobs[name] for name in names]))))
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
