"""Play the translated game with the check of unsigned 16-bit indexes on.

  PORT_LOWER=<this clone> python3 tests/native/lower/index_run.py

An index of type unsigned that is 8000h or more at run time meant a step
backwards within the segment in DOS and is 32 KB or more forwards on the
host. The translator
wraps every such index in LOWER_INDEX; built with -DDOS_LOWER_CHECK_INDEX
-DDOS_LOWER_LOG_INDEX the program names each place once on stderr.

The build and the scripts are those of tests/native/dos/program_check.py
(title, menu, briefing, ten minutes of the first mission, options) and a
second script with an hour of that mission. Prints the places that fired;
exit status 0 whether or not there are any: the list is the result. Rejection:
without adaptation L1 the place ini.c:292 must be named.
"""
import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
os.environ.setdefault('DUNE2_PORT_BUILD', str(ROOT / 'build/dune2/index-run'))
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / 'tests/native/dos'))
import adaptations_check as adaptations  # noqa: E402
import program_check  # noqa: E402

FLAGS = '-DDOS_LOWER_CHECK_INDEX -DDOS_LOWER_LOG_INDEX'


def main():
    if not (program_check.GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % program_check.GAME)
        return 77
    tree = adaptations.prepare(adaptations.translator())
    adaptations.check_translation(tree, adaptations.config())
    wrapped = sum(text.count('LOWER_INDEX(') for text in (
        path.read_text(encoding='latin-1') for path in (tree / 'build/port/v100').rglob('*.c')))
    print('%d indexes of type unsigned are checked in the translated files' % wrapped)
    program_check.OPTIONS = ['-DCMAKE_C_FLAGS=' + FLAGS]
    program = program_check.build(tree, 'index', 'OFF')
    places = {}
    long_script = program_check.SCRIPT.replace('wait 600\n', 'wait 3600\n')
    assert long_script != program_check.SCRIPT
    for name, script in (('script of program_check', program_check.SCRIPT), ('an hour of the mission', long_script)):
        program_check.SCRIPT = script
        status, frames, text = program_check.play(program, 'index')
        found = re.findall(r'^dos index (\S+):(\d+): (\d+)', text, re.M)
        print('%s: exit %d, %d frames, %d places with an index of 8000h or more' % (name, status, len(frames), len(found)))
        for file, line, index in found:
            places.setdefault((file, int(line)), int(index))
    for (file, line), index in sorted(places.items()):
        print('  %s:%d first index %d (%04Xh, as a signed number %d)' % (file, line, index, index, index - 65536))
    # Rejection: without adaptation L1 (ini.c:292, text[strlen(text) - 1]
    # of an empty text) that place must be named.
    config = adaptations.config()
    config['adaptations'] = [entry for entry in config['adaptations'] if entry.get('id') != 'L1']
    config['order_sites'] = [entry for entry in config.get('order_sites') or () if entry['file'] == 'game/ini.c']
    side = tree / 'build/port/without-L1'
    (tree / 'without-L1.json').write_text(json.dumps(config))
    adaptations.run(sys.executable, 'tools/dune2_port_lower.py', '--config', 'without-L1.json', '--out', side,
                    '--source-root', 'src/dune2', 'src/dune2/game/ini.c', cwd=tree)
    target = tree / 'build/port/v100/game/ini.c'
    good = target.read_bytes()
    target.write_bytes((side / 'game/ini.c').read_bytes())
    program_check.SCRIPT = long_script.replace('wait 3600\n', 'wait 600\n')
    status, frames, text = program_check.play(program_check.build(tree, 'index', 'OFF'), 'index-rejection')
    target.write_bytes(good)
    fired = re.findall(r'^dos index (\S*ini\.c):(\d+): (\d+)', text, re.M)
    print('rejection: without adaptation L1 exit %d, %s' % (
        status, 'named: %s:%s index %s' % fired[0] if fired else 'NO PLACE NAMED'))
    return 0 if fired else 1


if __name__ == '__main__':
    sys.exit(main())
