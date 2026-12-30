#!/usr/bin/env python3
"""The sound of whole sessions, the port against DOS.

  python3 tests/native/dos/sound_dos_check.py [session ...]

Needs the recordings of sound_dos_record.py in build/dune2/sound-dos or in the
folder that DUNE2_SOUND_RECORDINGS names; without them, the game or the
translator the check is not run (status 77).

For each recording:
  driver   the sequences that the original started, given to the FM driver of
           the port (sound_dos_fm.py): in every interrupt of the whole session,
           72 a second, the same registers get the same values in the same
           order as DOSBox wrote them down
  game     the port plays the session with the input of the recording at the
           same clock ticks (sound_dos_port.py). Each piece of music of the
           recording is compared with the same piece in the port, in the same
           session or, when chance chose another there, in any other: the
           registers of channels 0 to 5 are the same after every interrupt, those
           of 6 to 8 until the first effect that only one of them has; and
           where no effect differs, the writes come in the same order
  samples  where chance has no part the same samples in the same order; no
           effect gives way to one of lower priority; and a word of a message
           follows the one before as soon as in DOS: the median of the pauses
           under WORDS milliseconds is within CLOSE of that of DOS, and at least
           as many are shorter than CLOSE, less a tenth (more is no fault: the
           port reads files and draws in no time)

What chance decides (which piece a mission has, the battle) is counted, not
compared. Fades are left out: they begin where the piece before was stopped.

Rejection: another value for an instrument, an interrupt of writes one tick
late, in the recording against the driver and in the port against the
recording, another sample, and a program that sees the end of a sample only
at an interrupt of the timer."""
import os
import shutil
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE)]
import slots  # noqa: E402
import sound_dos_fm as fm  # noqa: E402
import sound_dos_port as port  # noqa: E402

ROOT = HERE.parents[2]
GAME = ROOT / 'binaries/game-v1.0'
RECORDINGS = Path(os.environ.get('DUNE2_SOUND_RECORDINGS', ROOT / 'build/dune2/sound-dos'))
CALM = ('finale', 'manual', 'save_load', 'session')     # no battle
SHORT = 20                      # interrupts; a piece that was replaced at once
WORDS, CLOSE = 60, 1            # milliseconds
SPEAKING = ('harvest', 'late', 'lose', 'win')


def archive(path):
    """name -> bytes of the files in a PAK"""
    data, entries, at = path.read_bytes(), [], 0
    while not entries or at < entries[0][1]:
        start = int.from_bytes(data[at:at + 4], 'little')
        if not start:
            break
        end = data.index(b'\0', at + 4)
        entries.append((data[at + 4:end].decode('latin-1'), start))
        at = end + 1
    ends = [start for _, start in entries[1:]] + [len(data)]
    return {name: data[start:end] for (name, start), end in zip(entries, ends)}


def one(folder, include, program, out):
    """All that is needed of a recording."""
    files = archive(GAME / 'SOUND.PAK')
    out.mkdir(parents=True, exist_ok=True)
    driver = fm.Driver(files, out, include)
    results, left = fm.follow_all(driver, folder)
    logs = [port.Log(path, files) for path in port.play(program, folder, out / 'port')]
    return dict(left=left,
                driver=[{k: r[k] for k in ('ticks', 'writes', 'wrong', 'heads', 'unused')} | {'starts': len(r['starts'])}
                        for r in results],
                theirs=[port.pieces(r['starts'], r['stream'], files) for r in results],
                ours=[port.pieces(log.starts, log.stream, files) for log in logs],
                heard=port.heard(folder, len(results)), played=[log.voices for log in logs])


def same_piece(ours, theirs):
    """(kind, what differs) of a piece of music"""
    found = port.compare(ours, theirs)
    first = min(found['channels'].values(), default=found['length'])
    if first < min(found['effect'], found['length']) or min(found['channels'], default=9) < 6:
        return 'different', found
    if found['channels'] or found['effect'] < found['length']:
        return 'effects', found
    return ('same' if found['order'] == found['length'] else 'order'), found


def music(results, say=print):
    """Every piece of the recordings against the port; the failures."""
    everything = [piece for result in results.values() for run in result['ours'] for piece in run if piece[1] >= SHORT]
    count, ticks, wrong = Counter(), Counter(), []
    for name, result in results.items():
        for ours, theirs in zip(result['ours'], result['theirs']):
            for piece in theirs:
                if piece[0][1] == port.FADE or piece[1] < SHORT:
                    count['fades and pieces that ended at once'] += 1
                    continue
                own = [other for other in ours if other[0] == piece[0] and other[1] >= SHORT]
                found = [same_piece(other, piece) for other in own or everything if other[0] == piece[0]]
                if not found:
                    count['never played by the port'] += 1
                    continue
                wrong += ['%s: %s %d: %s' % (name, *piece[0], row[1]) for row in found if row[0] in ('different', 'order')]
                # Of several the one that can be followed longest is counted.
                kind, best = max(found, key=lambda row: min(row[1]['effect'], row[1]['length']))
                count['compared'] += 1
                count['in the same session'] += bool(own)
                count[kind] += 1
                ticks[kind] += best['length']
    say('music: %d pieces of the recordings compared, %d with the same session: %d with every write the same in the same '
        'order (%.0f minutes), %d the same on channels 0..5 and on 6..8 up to another effect (%.0f minutes)' % (
            count['compared'], count['in the same session'], count['same'], ticks['same'] / 72 / 60,
            count['effects'], ticks['effects'] / 72 / 60))
    say('music: not compared: %d fades and pieces that ended at once, %d never played by the port' % (
        count['fades and pieces that ended at once'], count['never played by the port']))
    if not count['compared']:
        wrong.append('no music')
    return wrong


def samples(results, say=print):
    keys = []
    for path in sorted(GAME.glob('*.PAK')):
        for name, voc in archive(path).items():
            at = int.from_bytes(voc[20:22], 'little') if name.endswith('.VOC') else len(voc)
            while at < len(voc) and voc[at]:
                size = int.from_bytes(voc[at + 1:at + 4], 'little')
                if voc[at] == 1:
                    keys.append((fnv(voc[at + 6:at + 4 + size]), name))
                at += 4 + size
    level = port.priorities(keys)
    wrong, calm = [], 0
    for name, result in results.items():
        for number, (theirs, ours) in enumerate(zip(result['heard'], result['played']), 1):
            a, b = ([voice[1:5] for voice in side] for side in (theirs, ours))
            if name.split('/')[0] in CALM:
                calm += len(a)
                if [voice[:3] for voice in a] != [voice[:3] for voice in b]:
                    wrong.append('%s: run %d has other samples' % (name, number))
    say('samples: %d in the sessions without a battle, the same in the port: bytes, rate and order' % calm)
    for side, what in (('heard', 'DOS '), ('played', 'port')):
        ends, pauses = Counter(), []
        for name, result in results.items():
            for voices in result[side]:
                unknown = [voice for voice in voices if voice[1] not in level]
                if unknown:
                    wrong.append('%s: %d samples that audio.c does not name' % (name, len(unknown)))
                    continue
                found = port.rules(voices, level)
                ends.update(found)
                pauses += port.words(voices)
        pauses.sort()
        say('samples: %s %d heard to the end, cut by the next of the same priority %d, of a higher one %d, of a lower one '
            'after a message was ended %d, stopped %d; pause between words %.1f ms (median), at most %.1f' % (
                what, ends['whole'], ends['equal'], ends['higher'], ends['silenced'], ends['stopped'],
                pauses[len(pauses) // 2] if pauses else 0, pauses[-1] if pauses else 0))
        if ends['lower']:
            wrong.append('%s: %d effects gave way to one of lower priority' % (what.strip(), ends['lower']))
    return wrong


def quick(pauses):
    return sum(pause < CLOSE for pause in pauses) / len(pauses)


def spoken(theirs, ours, say=print):
    """The pauses between words of DOS and of the port."""
    theirs, ours = sorted(theirs), sorted(ours)
    if len(theirs) < 10 or len(ours) < 10:
        return []
    a, b = theirs[len(theirs) // 2], ours[len(ours) // 2]
    say('words: %d pauses in DOS, median %.2f ms, %.0f%% under %d ms; %d in the port, %.2f ms, %.0f%%' % (
        len(theirs), a, 100 * quick(theirs), CLOSE, len(ours), b, 100 * quick(ours)))
    return ['the port pauses otherwise between words'] if abs(a - b) > CLOSE or quick(ours) < quick(theirs) - .1 else []


def pauses_of(results, side):
    return [pause for result in results.values() for voices in result[side] for pause in port.words(voices)]


def on_the_grid(program, tree, folders, theirs):
    """The program with a clock that stands between two interrupts."""
    copy = program.WORK / 'grid'
    shutil.rmtree(copy, ignore_errors=True)
    shutil.copytree(ROOT / 'src/native', copy / 'src/native')
    for name in ('tools', 'binaries', 'tests', 'src/dune2'):
        (copy / name).symlink_to(ROOT / name)
    source = copy / 'src/native/dos/sound/audiodrv.c'
    text = source.read_text()
    changed = text.replace('return timer_clock + dos_timer_counts();', 'return timer_clock;')
    if changed == text:
        raise SystemExit('FAIL: nothing to change in audiodrv.c')
    source.write_text(changed)
    host, program.HOST = program.HOST, copy / 'src/native/dos'
    exe = program.build(tree, 'plain-grid', 'OFF')
    program.HOST = host
    files, pauses = archive(GAME / 'SOUND.PAK'), []
    with ThreadPoolExecutor(slots.AT_ONCE) as pool:
        jobs = [pool.submit(slots.placed, port.play, exe, folder, program.WORK / 'recordings' / name / 'grid')
                for name, folder in folders.items() if name.split('/')[0] in SPEAKING]
        for job in jobs:
            for log in job.result():
                pauses += port.words(port.Log(log, files).voices)
    found = spoken(theirs, pauses, lambda text: print('rejection, the end of a sample seen at an interrupt: ' + text))
    return [] if found else ['words']


def fnv(data):
    value = 2166136261
    for byte in data:
        value = (value ^ byte) * 16777619 & 0xffffffff
    return value


def rejections(folder, include, out, result):
    """What a changed recording gives; the names of those not noticed."""
    files = archive(GAME / 'SOUND.PAK')
    driver = fm.Driver(files, out, include)
    rows, whole = fm.runs(folder), fm.captures(folder)
    missed = []

    def follow(change):
        captures = [(dict(registers), list(writes)) for registers, writes in whole]
        writes = captures[0][1]
        writes[:] = change(writes[:1500])
        limit = writes[-1][0] + 1
        found = driver.follow(rows[0], captures[:1], limit)
        return len(found['wrong'])

    def instrument(writes):
        at = next(i for i, w in enumerate(writes) if i > 500 and 0x40 <= w[1] <= 0x55)
        return writes[:at] + [(writes[at][0], writes[at][1], writes[at][2] ^ 1)] + writes[at + 1:]

    def late(writes):
        at = next(i for i, w in enumerate(writes) if i > 500 and w[0] - writes[i - 1][0] > 2 * fm.PERIOD)
        end = next(i for i in range(at + 1, len(writes)) if writes[i][0] - writes[i - 1][0] > fm.PERIOD / 2)
        return writes[:at] + [(t + fm.PERIOD, r, v) for t, r, v in writes[at:end]] + writes[end:]

    plain = follow(lambda writes: writes)
    counts = [follow(instrument), follow(late)]
    if plain or not all(counts):
        missed.append('driver')
    ours, theirs = next((a, b) for a in result['ours'][0] for b in result['theirs'][0]
                        if a[0] == b[0] and a[1] > 500 and same_piece(a, b)[0] == 'same')
    ticks = sorted(theirs[3])
    tick = next(t for t in ticks if t > 100 and t + 1 not in theirs[3])
    changed = {k: list(v) for k, v in theirs[3].items()}
    register, value = changed[tick][-1]
    changed[tick][-1] = register, value ^ 1
    other = same_piece(ours, (*theirs[:3], changed))[0]
    changed = {k + (k == tick): v for k, v in theirs[3].items()}
    moved = same_piece(ours, (*theirs[:3], changed))[0]
    if 'same' in (other, moved):
        missed.append('game')
    altered = {'session/1': dict(result, heard=[[[a[0], *b[1:]] for a, b in zip(run, run[::-1])] for run in result['heard']])}
    if not samples(altered, lambda text: None):
        missed.append('samples')
    print('rejection: another value of an instrument %d, an interrupt one tick late %d differing interrupts of the driver; '
          'the piece of music in the port then %s and %s; another sample %s' % (*counts, other, moved, 'missed' if 'samples' in missed else 'noticed'))
    return missed


def main():
    chosen = sys.argv[1:]
    folders = {'%s/%s' % (path.parent.parent.name, path.parent.name): path.parent
               for path in sorted(RECORDINGS.glob('*/[0-9]*/plays.json'))
               if not chosen or path.parent.parent.name in chosen}
    if not folders or not (GAME / 'SOUND.PAK').is_file():
        print('NOT RUN: %s' % ('no game files in %s' % GAME if folders else
                               'no recordings in %s; see sound_dos_record.py' % RECORDINGS))
        return 77
    import program_check as program
    program.WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/sound-dos-check'))
    program.adaptations.WORK = program.WORK / 'translation'
    tree = program.adaptations.prepare(program.adaptations.translator())
    program.adaptations.check_translation(tree, program.adaptations.config())
    exe = program.build(tree, 'plain', 'OFF')
    include, out = exe.parent / 'dune2_port', program.WORK / 'recordings'
    shutil.rmtree(out, ignore_errors=True)
    failed = list(map(str, program.failures))
    results = dict(zip(folders, slots.each([(one, folder, include, exe, out / name)
                                            for name, folder in folders.items()])))
    total = Counter()
    for name, result in results.items():
        for number, row in enumerate(result['driver'], 1):
            total.update(runs=1, ticks=row['ticks'], writes=row['writes'], starts=row['starts'], wrong=len(row['wrong']))
            if row['wrong'] or row['heads'] or row['unused']:
                failed.append(name)
                print('%s run %d: %d interrupts differ, the first %s; registers at the head %s; %d starts not used' % (
                    name, number, len(row['wrong']), row['wrong'][:1], row['heads'][:3], row['unused']))
        if result['left']:
            failed.append(name)
            print('%s: %d writes of the recording belong to no run' % (name, result['left']))
    print('driver: %d recordings, %d runs of the program, %d starts, %.0f minutes: %d writes, all but those of %d interrupts '
          'the same in the same order in the same interrupt' % (
              len(results), total['runs'], total['starts'], total['ticks'] / 72 / 60, total['writes'], total['wrong']))
    theirs = pauses_of(results, 'heard')
    for text in music(results) + samples(results) + spoken(theirs, pauses_of(results, 'played')):
        failed.append('port')
        print('  ' + text[:300])
    name = next((name for name in results if name.startswith('session/')), next(iter(results)))
    failed += ['rejection ' + what for what in rejections(folders[name], include, out / name, results[name])]
    if len(theirs) >= 10:
        failed += ['rejection ' + what for what in on_the_grid(program, tree, folders, theirs)]
    print('%d recordings, %s' % (len(results), 'failed: ' + ', '.join(sorted(set(failed))) if failed else
                                 'all that is compared agrees'))
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
