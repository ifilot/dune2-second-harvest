#!/usr/bin/env python3
"""How often the harvester of session harvest leaves the refinery before the
mission is won. An open question, not a check (docs/classic.md, What is not proven).

  harvest_count.py [--shifts N] EXE       the port
  harvest_count.py --dos [DIR]            the recordings of sound_dos_record.py

Counted are the samples ODEPLOY.VOC ("deployed", 8769 bytes) before OWIN.VOC,
in DOS from events.jsonl, in the port from --sound-log. The port gets the input
of recordings 1 to 3 at its clock ticks, once as it was (shift 0) and with every
tick above 2500 (the mission and after) K ticks later, K from 1 to N."""
import json
import re
import shutil
import subprocess
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
import sound_dos_port as port  # noqa: E402
from sound_dos_fm import runs  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]
RECORDINGS = ROOT / 'build/dune2/sound-dos/harvest'
DEPLOYED, WON, MISSION = 336402712, 3173020671, 2500
OUT = ROOT / 'build/dune2/harvest-count'


def played(program, number, shift):
    folder, place = RECORDINGS / str(number), OUT / ('%d-%d' % (number, shift))
    shutil.rmtree(place, ignore_errors=True)
    place.mkdir(parents=True)
    later = lambda m: 'tick %d' % (int(m[1]) + (shift if int(m[1]) > MISSION else 0))  # noqa: E731
    (place / 'script').write_text(re.sub(r'^tick (\d+)$', later, port.script(runs(folder)[0]), flags=re.M))
    shutil.copytree(folder / 'before1', place / 'saves')
    clock = json.loads((ROOT / 'tests/dune2/play_session/harvest.json').read_text())['clock']
    subprocess.run([program, '--headless', '--virtual-clock', '--script', str(place / 'script'), '--saves',
                    str(place / 'saves'), '--clock', clock, '--sound-log', str(place / 'log'),
                    str(ROOT / 'binaries/game-v1.0')], capture_output=True)
    lines = [line.split() for line in (place / 'log').read_text().splitlines()]
    return number, shift, [(int(w[0]), int(w[5])) for w in lines if w[2] == 'voice']


def recorded(folder):
    rows = [json.loads(line) for line in (folder / 'events.jsonl').read_text().splitlines()]
    return folder.name, 'DOS', [(row['ticks'], row['fnv']) for row in rows if row.get('voice') == 1]


def main():
    words = sys.argv[1:]
    if words[:1] == ['--dos']:
        found = [recorded(folder) for folder in sorted(Path(*(words[1:] or [RECORDINGS])).glob('[0-9]*'))]
    else:
        shifts = int(words[words.index('--shifts') + 1]) if '--shifts' in words else 16
        with ThreadPoolExecutor(6) as pool:
            found = list(pool.map(lambda job: played(words[-1], *job), [(n, k) for n in (1, 2, 3) for k in range(shifts + 1)]))
    count = Counter()
    for number, shift, voices in found:
        won = next((tick for tick, key in voices if key == WON), None)
        times = [tick for tick, key in voices if key == DEPLOYED and (won is None or tick < won)]
        count[len(times)] += 1
        print('recording %s, shift %s: deployed at %s, won at %s' % (number, shift, times, won))
    print('%d runs; times deployed before the mission was won: %s' % (len(found), ', '.join(
        '%d in %d' % row for row in sorted(count.items()))))


if __name__ == '__main__':
    main()
