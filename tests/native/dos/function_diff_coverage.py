#!/usr/bin/env python3
"""One line for every translated function: what the comparisons with the
original show for it.

  python3 tests/native/dos/function_diff.py -n 100
  python3 tests/native/dos/function_diff.py --real -n 40
  python3 tests/native/dos/function_diff_screen_check.py
  python3 tests/native/dos/function_diff_flow_check.py
  python3 tests/native/dos/function_diff_steps.py -s 200 --reached
  python3 tests/native/dos/function_diff_steps.py -s 100 --reached --teams
  python3 tests/native/dos/function_diff_steps.py -s 200 --reached --saves FILE...
  python3 tests/native/dos/function_diff_coverage.py > build/port-diff-coverage.txt

Reads report.json, report-real.json, report-screen.json, report-flow.json,
report-flow-open.json (rows that are not equal), reached.json,
reached-teams.json and reached-saves.json of build/dune2/port-diff
and the translator's report."""
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import function_diff_core as core  # noqa: E402

# Compared with the original by another check, which was read to run it on
# both sides: names -> check.
COVERED = [
    (('load_info', 'load_map', 'load_houses', 'load_units', 'load_structures', 'load_teams', 'load_pc', 'save_info',
      'save_map', 'save_houses', 'save_units', 'save_structures', 'save_teams', 'save_pc'), 'savegame_check.py'),
    (('scenario_load', 'finish_load'), 'function_diff_steps.py (everything compared behind the loading of a mission)'),
    (('load_game',), 'function_diff_steps.py --saves (everything compared behind the loading)'),
    (('graphics_initialize',), 'graphics_check.py'),
    (('wsa_open', 'wsa_close', 'wsa_display', 'wsa_frame_count', 'wsa_add_far_offset', 'wsa_frame_offset'),
     'wsa_translated_check.py'),
    (('font_bind',), 'function_diff_screen_check.py (binds the fonts its text rows draw with)'),
    (('memory_allocate', 'memory_release'), 'save_memory_check.py, in the running port only: order and size of the '
     'heap blocks against DOS; the function is not run by itself'),
]
# One call of the library with a counter around it. tests/native/rtl/check.py
# (t_file.c) compares that call with Borland's; the two lines around it are
# compared by nothing.
WRAPPERS = ('file_getdisk', 'file_dos_close', 'file_unlink', 'file_dos_seek', 'file_dos_read', 'file_dos_write',
            'file_dos_open')
# Why a function has no comparison, by name, else by its file.
BY_NAME = [
    (('house_pool_initialize', 'structure_pool_initialize', 'team_pool_initialize', 'unit_pool_initialize'),
     'takes the buffer of a whole pool; the start-up of the real states does this itself on both sides'),
    (('interpolate_step',), 'allocates from the heap of Borland, which the harness does not set up; no caller '
     '(its asm block alone: utility_check.py)'),
    (('map_unit_area', 'map_area', 'spice_edge', 'map_fog_edge', 'initialize_facing_table', 'error_adjust'),
     'static: the original side has no name to call'),
    (('victory_controls_draw', 'victory_controls_key'), 'no caller in the program; uses a null pointer'),
    (('fame_release',), 'releases blocks to the heap of Borland, which the harness does not set up'),
    (('picture_load',), 'reads through DOS handles the harness does not have; stubbed in the screen rows'),
]
BY_FILE = {
    'engine/files/': 'DOS file calls; no library check covers this function',
    'engine/memory/': 'Borland heap and DOS memory; no library check covers this function (farheap_check.py '
    'covers the library under it, not this)',
    'engine/text/': 'DOS file, or a console that waits for keys',
    'engine/video/': 'video BIOS, retrace or a file; no library check covers this function',
    'engine/time/': 'waits for the clock or reads the retrace port',
    'engine/input/': 'input recording: files and clock',
    'scenes/': 'pictures and animations in a timed loop; no row',
    'sound/': 'calls the sound driver with loaded sound files',
    'ui/': 'loops until input or for a time, or needs a dialog\'s data; no row',
    'game/': 'files, loops until input, or program start',
}
# Why every case of a row ends the same way.
SINGLE = {
    'no effect by its source': 'build_unused house_unused team_unused unit_unused resource_noop credits_mark '
                               'file_zero_long',
    'it has one path': 'purchase_upgrade purchase_load_gray',
    'its effect is sound, which is not compared here':
        'effect_sound effect_pulse vm_sound vm_house_sound vm_structure_voice image_stamp_sound audio_voice_pump ',
}
SINGLE = {name: reason for reason, names in SINGLE.items() for name in names.split()}


def rows(name):
    """function -> (verdict, cases, distinct outcomes) of a report."""
    path = core.WORK / name
    out = {}
    for key, r in json.loads(path.read_text()).items():
        verdict = ('differs' if r.get('different') else 'host side died' if r.get('crashes')
                   else 'not run' if r.get('error') or not r.get('cases') else 'equal')
        key = key.rstrip('+')
        old = out.get(key, ('not run', 0, 0))
        order = ('not run', 'equal', 'host side died', 'differs')
        out[key] = (max(old[0], verdict, key=order.index), old[1] + r.get('cases', 0), max(old[2], r.get('distinct', 0)))
    return out


def main():
    report = json.loads((core.WORK / 'translation/tree/build/port/v100/report.json').read_text())
    made = rows('report.json')
    real = rows('report-real.json')
    screen = rows('report-screen.json')
    scripted = rows('report-flow.json')
    if (core.WORK / 'report-flow-open.json').exists():
        # an open row that is equal in a short run differs in a longer one
        for name, r in rows('report-flow-open.json').items():
            scripted.setdefault(name, ('differs', r[1], r[2]) if r[0] == 'equal' else r)
    reached = set(json.loads((core.WORK / 'reached.json').read_text()))
    for name in ('reached-teams.json', 'reached-saves.json'):
        reached |= set(json.loads((core.WORK / name).read_text()))
    unproven = 0
    totals, lines = {}, []
    for item in report['files']:
        functions = item.get('functions')
        if not functions:
            continue
        lines.append('\n%s' % item['file'])
        for name in functions:
            a, b, c, d = made.get(name), real.get(name), screen.get(name), scripted.get(name)
            covered = next((check for names, check in COVERED if name in names), None)
            passed = 'runs in the equal passes' if name in reached else ''
            omitted = functions[name]['status'] == 'omitted'
            equal = [r for r in (a, b, c, d) if r and r[0] == 'equal']
            if equal or ((a or b or c or d) and not covered and name not in WRAPPERS):
                outcomes = max((r[2] for r in equal), default=0)
                if equal and outcomes > 1:
                    group = 'equal'
                    text = 'equal, %d cases, %d outcomes' % (sum(r[1] for r in equal), outcomes)
                elif equal:
                    group = 'equal, one outcome'
                    text = 'equal, %d cases, one outcome: %s' % (
                        sum(r[1] for r in equal), SINGLE.get(name, 'the generated states reach one path'))
                else:
                    group = 'row not equal'
                    unproven += not passed
                    text = ''
                for label, r in (('made-up worlds', a), ('real states', b), ('screen', c), ('scripted clock and keys', d)):
                    if r and r[0] != 'equal':
                        text += '%s%s: %s (%d cases)' % ('; ' if text else '', label, r[0], r[1])
                if passed:
                    text += '; ' + passed
            elif name in WRAPPERS:
                group = 'a wrapper of a checked library call'
                text = 'one library call (tests/native/rtl/check.py t_file.c); the wrapper itself not compared'
            elif covered:
                group = 'covered by another check'
                text = 'covered by ' + covered
            elif passed:
                group = 'only inside whole passes or loading'
                text = 'no row of its own; ' + passed
            else:
                group = 'not compared here'
                text = next((why for names, why in BY_NAME if name in names),
                            next((why for start, why in BY_FILE.items() if item['file'].startswith(start)), '?'))
                text = 'not compared: ' + text
                unproven += 1
            if omitted:
                text = 'not translated, the host has its own; ' + text
            totals[group] = totals.get(group, 0) + 1
            lines.append('  %-32s %s' % (name, text))
    print('Coverage of the translated functions of v1.0 (function_diff_coverage.py)')
    print('=' * 72)
    print('"runs in the equal passes": the original function ran while a mission was\n'
          'loaded and updated with every compared byte equal; that says nothing about\n'
          'the paths it did not take.\n')
    for group, count in totals.items():
        print('%5d  %s' % (count, group))
    print('%5d  in all: %d translated, %d left out by the translator (marked)' % (
        sum(totals.values()), report['total']['functions_lowered'], report['total']['functions_omitted']))
    print('%5d  without any proof: not compared, or a row not equal and not in the passes' % unproven)
    print('\n'.join(lines))


if __name__ == '__main__':
    main()
