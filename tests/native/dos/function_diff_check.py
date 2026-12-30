#!/usr/bin/env python3
"""The check of function_diff.py: translate and build the game, run every
function of the table as original and as translated code, and make sure that
a planted wrong constant is found.

  python3 tests/native/dos/function_diff_check.py

The port as it is must need no repair: every row is equal. (A difference that
is known and not yet corrected goes into function_diff.REPAIRS; the check then
applies it and says so.) Exit status 77: unicorn, gdb or the map of the relink is missing."""
import json
import os
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import slots  # noqa: E402
CASES = 24
TEAM_CASES = 72         # of the functions of PLANTED_TEAMS: many kinds of member and target, and quick
# a wrong constant in Facing_To_16 (its text is the same in v1.0 and v1.07),
# found by the function and not by a line of it
PLANTED = ('game/map.c', '& 240', '& 112', 'Facing_To_16')
TEAM = 'game/team.c'
# (what, row, file, old text, new text) for function_diff.planted(): a mistake
# in every branch of the team functions, whose states world.team_state makes
PLANTED_TEAMS = [
    ('one member more', 'team_members', TEAM, 'script_team->members', 'script_team->members + @'),
    ('the maximum for the minimum', 'team_minimum', TEAM, 'script_team->minimum',
     '(@ ? script_team->maximum : script_team->minimum)'),
    ('no target', 'team_target', TEAM, 'script_team->target', '(@ ? 0 : script_team->target)'),
    ('a full team takes one more', 'team_recruit', TEAM, '>= script_team->maximum', '>= script_team->maximum + @'),
    ('any kind of movement', 'team_recruit', TEAM, '.movement != script_team->kind)',
     '.movement != script_team->kind && !@)'),
    ('the last free unit, not the nearest', 'team_recruit', TEAM, '(!nearest)', '(!nearest || @)'),
    ('a team at its minimum gives none away', 'team_recruit', TEAM, 'donor->members <= donor->minimum',
     'donor->members <= donor->minimum - @'),
    ('the centre one tile to the right', 'team_centroid', TEAM, 'x = lower_udiv16(x, count);',
     'x = lower_udiv16(x, count) + @;'),
    ('gathering at tile 3', 'team_centroid', TEAM, 'staging_tile = 2;', 'staging_tile = 2 + @;'),
    ('the radius one larger', 'team_formation', TEAM, '(to_center > radius)', '(to_center > radius + @)'),
    ('a member on its way may be 3 tiles off', 'team_formation', TEAM, '(radius + 2)', '(radius + 2 + @)'),
    ('units for a kamikaze team', 'team_attack', TEAM, 'action == 3', 'action == 3 && !@'),
    ('no new place to gather', 'team_attack', TEAM, 'script_team->target != target)',
     'script_team->target != target && !@)'),
    ('a member that attacks already is sent again', 'team_strike', TEAM, '(unit->action != 0) ||',
     '(unit->action != 0) || @ ||'),
    ('its target is not looked at', 'team_strike', TEAM, '(unit->target_attack != script_team->target)',
     '(unit->target_attack != script_team->target && !@)'),
    ('its range is not looked at', 'team_strike', TEAM, '(!unit->target_move) &&', '(!unit->target_move) && !@ &&'),
    ('another side of the target', 'team_strike', TEAM, '- 64)', '- 64 + 32 * @)'),
    ('an occupied tile as the goal', 'team_strike', TEAM, '!Cell_Object((int16_t)tile)',
     '(!Cell_Object((int16_t)tile) || @)'),
    ('kamikaze members do not gather', 'team_strike', TEAM, 'unit->target_move != staging)',
     'unit->target_move != staging && !@)'),
    ('the script goes on in another action', 'team_action', TEAM, 'script_team->action != action)',
     'script_team->action != action && !@)'),
    ('the action stays', 'team_restore', TEAM, 'initial_action != script_team->action)',
     'initial_action != script_team->action && !@)'),
]
# what is not in the program of v1.07: the place to gather is switched off there
NOT_IN_V107 = ('kamikaze members do not gather',)
PLANTED_SCREEN = ('ui/gui.c', 'maximum >> 2', 'maximum >> 1', 'draw_meter')


def missing():
    try:
        import unicorn  # noqa: F401
    except ImportError:
        return 'the Python package unicorn'
    for tool in ('gdb', 'cmake', 'ninja'):
        if not shutil.which(tool):
            return tool
    if os.environ.get('DIFF_VERSION') == 'v107':
        sys.path.insert(0, str(HERE.parents[2] / 'tools'))
        import dune2_port_emu_v107 as v107
        if v107.missing():
            return '%s (make original)' % ', '.join(v107.missing())
    elif not (HERE.parents[2] / 'build/original/v100/DUNE2.MAP').exists():
        return 'build/original/v100/DUNE2.MAP (make original)'
    return None


def planted_teams(diff, changes):
    """(number found, the ones that no case of their row shows)."""
    try:
        sides, worlds = diff.load(False, diff.variant('game_mutant_teams.so', diff.planted([c[1:] for c in changes])))
    except diff.Missing as error:
        return 0, ['nothing to plant, %s' % error]
    rows = dict(diff.table())
    lost = []
    for number, (what, row, *_) in enumerate(changes, 1):
        if not diff.run(sides, worlds, [(row, rows[row] + ['!%d' % number])], TEAM_CASES)[row]['different']:
            lost.append(what)
    return len(changes) - len(lost), lost


def main(screen=False):
    """screen: the drawing rows, on real missions with a screen."""
    name = 'function_diff%s_check' % ('_screen' if screen else '')
    lacking = missing()
    if lacking:
        print('%s: not run, missing %s' % (name, lacking))
        return 77
    import function_diff as diff
    import function_diff_core as core
    jobs = slots.AT_ONCE
    core.build()
    # Every case, whatever the machine's load: a case left out for time would
    # be compared on a quiet machine and not on a busy one.
    diff.BUDGET, diff.ALARM = None, 120
    if screen:
        diff.LIMIT = 300_000_000
    planted, tokens = (PLANTED_SCREEN, ['0', '-1..300', '0..300']) if screen else (PLANTED, ['0..255'])
    failures = []
    shared = diff.variant('game_repaired.so', diff.REPAIRS) if diff.REPAIRS else None
    sides, worlds = diff.load(False, shared, screen=screen)
    rows = diff.table(screen=screen)
    teams = {c[1] for c in PLANTED_TEAMS}
    records = diff.parallel(sides, worlds, [r for r in rows if r[0] not in teams], CASES, jobs)
    more = [r for r in rows if r[0] in teams]
    if more:
        records.update(diff.parallel(sides, worlds, more, TEAM_CASES, jobs))
    if core.V107:      # functions that v1.07 does not have
        records = {k: r for k, r in records.items() if r.get('error') != 'not on both sides'}
    lines = diff.report(sides, records)
    (core.WORK / ('report%s.txt' % ('-screen' if screen else ''))).write_text('\n'.join(lines) + '\n')
    (core.WORK / ('report%s.json' % ('-screen' if screen else ''))).write_text(json.dumps(records, indent=1))
    for text, record in zip(lines, records.values()):
        if diff.verdict(record) != 'equal':
            failures.append(text)
    cases = sum(r['cases'] for r in records.values())
    stopped = sum(sum(r.get('stopped', {}).values()) for r in records.values())
    cut = sum(r.get('cut', 0) for r in records.values())
    if cut:
        failures.append('%d cases were not run' % cut)
    # map_area: Unit_Mark is where its reach past an array showed (adaptation S1)
    if not screen and diff.verdict(records.get('Unit_Mark', {})) != 'equal':
        failures.append('Unit_Mark differs: map_area needs adaptation S1')

    found = False
    try:
        mutant = diff.variant('game_mutant.so', [planted])
    except diff.Missing as error:
        failures.append('rejection check: nothing to plant, %s' % error)
    else:
        sides, worlds = diff.load(False, mutant, screen=screen)
        caught = diff.run(sides, worlds, [(planted[3], tokens)], CASES)[planted[3]]
        found = bool(caught['different'])
        if not found:
            failures.append('rejection check: the planted constant in %s was not found' % planted[3])

    found_teams = 0
    if not screen:
        changes = [c for c in PLANTED_TEAMS if not (core.V107 and c[0] in NOT_IN_V107)]
        found_teams, lost = planted_teams(diff, changes)
        failures += ['rejection check: not found: ' + what for what in lost]

    for text in failures:
        print(text)
    for file, old, new, *_ in diff.REPAIRS:
        print('%s: compared with a correction that the port does not have: %s %s -> %s'
              % (name, file, old, new))
    # rows x CASES (and the more of TEAM_CASES) = run + stopped by the DOS side's
    # limits, the same on every machine
    print('%s: %d rows x %d: %d cases run, %d stopped on the DOS side, %d failures, %s repair, '
          'planted constant %s%s' % (name, len(records), CASES, cases, stopped, len(failures),
                                   'no' if not diff.REPAIRS else 'with', 'found' if found else 'NOT found',
                                   '' if screen else ', %d of %d in the team functions' % (found_teams, len(changes))))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
