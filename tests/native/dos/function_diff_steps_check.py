#!/usr/bin/env python3
"""The short form of function_diff_steps.py: whole update passes on a few real
missions, with their loading.

  python3 tests/native/dos/function_diff_steps_check.py

Exit status 77: what function_diff_check.py needs is missing."""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import function_diff_check as check  # noqa: E402

MISSIONS = [('H', 2), ('A', 5), ('O', 12), ('H', 18)]
STEPS = 100
# with units for the teams, long enough for the game's own TEAM.EMC to gather,
# pick targets and strike; every function of function_diff_steps.TEAM_CALLS must have run,
# and a kamikaze team must have been sent to its place to gather
TEAMS = [('A', 5), ('O', 9), ('A', 13), ('H', 17), ('H', 22), ('A', 22), ('O', 20)]
TEAM_STEPS = 80
# saved games with a palace of the player that is selected and loads its weapon:
# every 60 ticks the pass counts it down and draws the panel, which is compared
# on the screen. Rejection: the name in the panel one pixel to the right.
PALACE, PALACE_STEPS = {False: 'palace.dat', True: 'v107/palace-v107.dat'}, 60
PANEL = [('panel_draw', 'ui/gui.c', 'text_format_draw(title, 288,', 'text_format_draw(title, 288 + @,')]
# rejection: without the sync of row 64 (R3) the explosions in that row must
# show as a difference
NO_SYNC = [('A', 1)]


def main():
    lacking = check.missing()
    if lacking:
        print('function_diff_steps_check: not run, missing %s' % lacking)
        return 77
    import function_diff as diff
    import function_diff_core as core
    import function_diff_steps as steps
    core.build()
    shared = diff.variant('game_repaired.so', diff.REPAIRS) if diff.REPAIRS else core.WORK / 'game.so'
    records = steps.run(shared, MISSIONS, STEPS)
    bad = 0
    moved = 0
    for key, record in records.items():
        print(steps.line(key, record))
        moved += record['moved']
        bad += bool(record['difference'] or record['stopped']) or record['steps'] != STEPS
    if not moved:
        print('no mission changed any unit: the passes showed nothing')
        bad += 1
    teams = steps.run(shared, TEAMS, TEAM_STEPS, teams=True)
    ran = {}
    for key, record in teams.items():
        print(steps.line(key, record))
        bad += bool(record['difference'] or record['stopped']) or record['steps'] != TEAM_STEPS
        for name, count in record.get('teams', {}).items():
            ran[name] = ran.get(name, 0) + count
    for name in steps.TEAM_CALLS + ('kamikaze',):
        if not ran.get(name):
            print('no team came to %s' % name)
            bad += 1
    path = HERE.parent / 'fixtures' / PALACE[core.V107]
    palace = [('save', path.name, str(path))]
    for key, record in steps.run(shared, palace, PALACE_STEPS, screen=True).items():
        print(steps.line(key, record))
        bad += bool(record['difference'] or record['stopped']) or record['steps'] != PALACE_STEPS
    try:
        mutant = diff.variant('game_mutant_panel.so', diff.planted(PANEL))
        record = steps.run(mutant, palace, PALACE_STEPS, screen=True, planted=True)[palace[0]]
        panel = "'screen +" in str(record['difference'])
    except diff.Missing as error:
        print('rejection check: nothing to plant, %s' % error)
        panel = False
    if not panel:
        print('rejection check: the name in the panel one pixel to the right was not found')
        bad += 1
    caught = all(r['difference'] for r in steps.run(shared, NO_SYNC, 20, sync=False).values())
    if not caught:
        print('rejection check: the passes without row64_sync were not found to differ')
        bad += 1
    for file, old, new, *_ in diff.REPAIRS:
        print('function_diff_steps_check: compared with a correction that the port does not have: %s %s -> %s'
              % (file, old, new))
    print('function_diff_steps_check: %d missions, %d passes, %d steps with changes, %d failures, '
          'row 64 sync left out %s; %d missions with manned teams, %d strikes, %d of them kamikaze; '
          'a palace that loads, a pixel in its panel %s' % (
              len(records), sum(r['calls'] for r in records.values()), moved, bad, 'found' if caught else 'NOT found',
              len(teams), ran.get('team_strike', 0), ran.get('kamikaze', 0),
              'found' if panel else 'NOT found'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
