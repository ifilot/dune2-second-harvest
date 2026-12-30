#!/usr/bin/env python3
"""Whole update passes of the original and of the translated game from the
start of real missions and from saved games, compared after every step.

  python3 tests/native/dos/function_diff_steps.py [-s STEPS] [H|A|O number ...]
  python3 tests/native/dos/function_diff_steps.py [-s STEPS] --saves FILE...

Both sides load the state with their own scenario_load and finish_load, or
with load_game. Then every step gives both the same clock values and does what
one turn of the game loop does with the game: row64_sync on the host (R3),
team_update_all, unit_update_all, structure_update_all, house_update_all (the
order of gameloop.c), then effect_update and image_stamp_update. Every
EXPLODE steps an explosion is set on a tile of row 64, where a Death Hand
reaches from the last row of a full-size map. All pools, the map and the
globals both sides have are compared after each step; the first difference
ends that state. DIFF_VERSION=v107 compares v1.07.

A team passes one script instruction every 5 to 12 ticks and first waits for
units, so its attack is hundreds of steps away. --teams gives the teams of the
mission their units at the start, near a building of their house, and turns
team_update_all TEAM_PASSES times in a step: the game's own TEAM.EMC then
gathers, picks targets and strikes."""
import argparse
import ctypes
import json
import os
import signal
import struct
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import function_diff as diff  # noqa: E402
import function_diff_core as core  # noqa: E402
import function_diff_real as real  # noqa: E402
import slots  # noqa: E402

PASSES = ('team_update_all', 'unit_update_all', 'structure_update_all', 'house_update_all', 'effect_update',
          'image_stamp_update')
TICKS = 5               # clock ticks of a step
TEAM_PASSES, TEAM_TICKS = 10, 12    # --teams: passes in a step, ticks between two of them
EXPLODE = 10            # steps between two explosions in row 64
# columns of row 64 whose tiles are not the script pointers of units 0 and 1,
# which the host does not carry
COLUMNS = (8, 12, 20, 28, 40, 44, 52, 60)
LIBRARY = ('_OvrDosHandle', 'driver_')      # state of code the program does not own
HOUSE_CONTACT, OBJECT_USED, HUNT = 0x0008, 1, 11
# what the shipped TEAM.EMC calls
TEAM_CALLS = ('team_members', 'team_minimum', 'team_recruit', 'team_centroid', 'team_formation', 'team_attack',
              'team_strike', 'team_action', 'team_restore', 'team_target')


def clocks(sides, now):
    for name in ('clock_game_ticks', 'clock_ui_ticks'):
        sides.set_int(name, now, 4)


def row64(sides):
    """What the game loop does on the host before the passes (R3): the row and
    units 0 and 1 are made to agree."""
    regions = {r.name: r for r in sides.regions}
    pool = regions['unit_pool']
    sync = sides.lib.row64_sync
    sync.argtypes = [ctypes.c_void_p] * 3
    sync.restype = None
    sync(regions['map_records'].host, pool.host, pool.host + sides.types.host_size(pool.element))


def wild(sides, difference):
    """A script position outside its program, the same distance from it on
    both sides. load_game leaves one in a record whose script was stopped
    (the DEFECT of savegame.c's save_pc), and the blocks of the two sides do
    not lie at the same addresses."""
    dos, host = difference[1:3]
    if not (isinstance(dos, tuple) and isinstance(host, tuple) and dos[0] == host[0] == 'abs'):
        return False
    for name in ('unit_script', 'build_script', 'team_script'):
        at = sides.public[name] + 4         # ScriptImage.data
        offset, segment = struct.unpack('<HH', sides.dos_bytes(at, 4))
        data = ctypes.c_void_p.from_address(ctypes.addressof(ctypes.c_char.in_dll(sides.lib, name)) + 8).value
        start = segment * 16 + offset
        if 0 <= dos[1] - start < 0x10000 and host[1] - (data - sides.memory) == dos[1] - start:
            return True
    return False


def compared(sides, found):
    """The differences that count."""
    return [x for x in found if not x[0].startswith(LIBRARY) and not wild(sides, x)]


def used_unit(sides, slot):
    element = next(r for r in sides.regions if r.name == 'unit_pool').element
    at = sides.types.field(element, 'flags')[0]
    return struct.unpack_from('<H', sides.get('unit_pool', slot), at)[0] & OBJECT_USED


def host_row(sides):
    return ctypes.string_at(next(r for r in sides.regions if r.name == 'map_records').host + 4096 * 4, 256)


def stir(sides):
    """Make something happen at once: the computer houses know of the player,
    and every third unit hunts."""
    for house in range(6):
        data = sides.get('house_pool', house)
        element = next(r for r in sides.regions if r.name == 'house_pool').element
        at = sides.types.field(element, 'flags')[0]
        flags = struct.unpack_from('<H', data, at)[0]
        if flags & 1:
            struct.pack_into('<H', data, at, flags | HOUSE_CONTACT)
            sides.put_field('house_pool', house, at, bytes(data[at:at + 2]))
    element = next(r for r in sides.regions if r.name == 'unit_pool').element
    flags_at = sides.types.field(element, 'flags')[0]
    hunters = 0
    for unit in range(102):
        data = sides.get('unit_pool', unit)
        if struct.unpack_from('<H', data, flags_at)[0] & OBJECT_USED and unit % 3 == 0:
            sides.call('unit_set_action', [('region', 'unit_pool', unit), HUNT])
            hunters += 1
    return hunters


def fields(sides, pool):
    """read(slot, field) of the DOS side's records."""
    element = next(r for r in sides.regions if r.name == pool).element

    def read(slot, field):
        at, kind = sides.types.field(element, field)
        return int.from_bytes(sides.get(pool, slot)[at:at + sides.types.dos_size(kind)], 'little')
    return read


def man(sides):
    """Units for the teams of the mission, as many as each may have, made by the
    game near a building of the house. Returns how many."""
    team, structure = fields(sides, 'team_pool'), fields(sides, 'structure_pool')
    unit_type = sides.variables['unit_types'][2]
    at, kind = sides.types.field(unit_type, 'movement')
    movement = [sides.dos_bytes(sides.public['unit_types'] + i * sides.types.dos_size(unit_type) + at, 1)[0]
                for i in range(18)]         # the types behind these are shots and the like
    made = 0
    for number in range(16):
        if not team(number, 'used'):
            continue
        owner, moves = team(number, 'owner'), team(number, 'kind')
        kinds = [i for i in range(1, 18) if movement[i] == moves]
        homes = [i for i in range(79) if structure(i, 'flags') & OBJECT_USED and structure(i, 'owner') == owner]
        if not kinds or not homes:
            continue
        home = structure(homes[number % len(homes)], 'position')
        for member in range(team(number, 'maximum')):
            x, y = (home >> 8 & 63) + member % 5 - 2 + number % 3, (home >> 24) + 3 + member // 5 + number % 4
            if 1 < x < 62 and 1 < y < 62:
                place = (y << 8 | 0x80) << 16 | x << 8 | 0x80
                unit, _ = sides.call('unit_create', [0xffff, kinds[member % len(kinds)], owner, place, 0],
                                     limit=50_000_000)
                made += unit is not None
    return made


def watch_teams(sides, counts):
    """Count the calls of the team functions, and the strikes of kamikaze teams
    that have a place to gather."""
    from unicorn import UC_HOOK_CODE
    team = fields(sides, 'team_pool')
    pool = next(r for r in sides.regions if r.name == 'team_pool')

    def called(name):
        def hook(uc, address, size, data):
            counts[name] = counts.get(name, 0) + 1
            if name == 'team_strike':
                offset, segment = struct.unpack('<HH', sides.dos_bytes(sides.public['script_team'], 4))
                slot = (segment * 16 + offset - pool.dos) // sides.types.dos_size(pool.element)
                if team(slot, 'action') == 3 and team(slot, 'staging_tile') and team(slot, 'target'):
                    counts['kamikaze'] = counts.get('kamikaze', 0) + 1
        return hook

    for address, name in sides.dos_functions.items():
        if name in TEAM_CALLS:
            sides.m.uc.hook_add(UC_HOOK_CODE, called(name), begin=address, end=address)
    sides.m.uc.ctl_flush_tb()


def picture(sides):
    """(units in use, their positions and hit points, structure hit points)."""
    out = []
    for name, count in (('unit_pool', 102), ('structure_pool', 82)):
        r = next(r for r in sides.regions if r.name == name)
        size = sides.types.dos_size(r.element)
        data = sides.dos_bytes(r.dos, size * count)
        at = {f: sides.types.field(r.element, f)[0] for f in ('flags', 'position', 'hitpoints')}
        used = [i * size for i in range(count) if data[i * size + at['flags']] & OBJECT_USED]
        out.append(tuple((struct.unpack_from('<I', data, i + at['position'])[0],
                          struct.unpack_from('<H', data, i + at['hitpoints'])[0]) for i in used))
    return out


def name_of(state):
    return '%s %2d' % state[:2] if state[0] != 'save' else state[1]


def mission(sides, files, pristine, state, steps, options):
    """The record of one state: ('H'|'A'|'O', number), or ('save', name, path).
    options: reached, sync, teams, screen, planted."""
    seen = set()
    if options.get('reached'):
        from unicorn import UC_HOOK_BLOCK
        sides.m.uc.hook_add(UC_HOOK_BLOCK, lambda uc, address, size, data:
                            seen.add(sides.dos_functions[address]) if address in sides.dos_functions else None)
    record = passes(sides, files, pristine, state, steps, options.get('sync', True), options.get('conflict', False),
                    options.get('teams', False), options.get('screen', False),
                    options.get('planted', False))
    record['reached'] = sorted(seen)
    return record


def passes(sides, files, pristine, state, steps, sync, conflict=False, teams=False, screen=False, planted=False):
    sides.restore(pristine)
    record = {'steps': 0, 'calls': 0, 'difference': None, 'stopped': None, 'moved': 0, 'hunters': 0, 'row64': 0}
    clocks(sides, 1000)
    try:
        if state[0] == 'save':
            sides.plant(files.save_stubs())
            found = real.load_save(sides, files, state[2], screen)
            if planted:         # change 1 of a library of function_diff.planted()
                ctypes.c_int.in_dll(sides.lib, 'planted_change').value = 1
        else:
            found = real.load(sides, files, state[1], 'HAO'.index(state[0]), finish=True)
    except core.DosStop as error:
        record['stopped'] = 'loading: %s' % error
        return record
    record['wild'] = sum(wild(sides, x) for x in found)
    found = compared(sides, found)
    if found:
        record['difference'] = 'loading: %r' % found[:3]
        return record
    record['loaded'] = 1
    start_ticks = struct.unpack('<I', sides.dos_bytes(sides.public['clock_game_ticks'], 4))[0]
    record['hunters'] = stir(sides)
    if teams:
        record['manned'], record['teams'] = man(sides), {}
        watch_teams(sides, record['teams'])
    before = picture(sides)
    start = before
    for step in range(steps):
        now = start_ticks + step * (TICKS if not teams else TEAM_PASSES * TEAM_TICKS)
        clocks(sides, now)
        sides.calls = [[], []]
        sides.mark()
        if sync:
            row64(sides)
        try:
            column = COLUMNS[step // EXPLODE % len(COLUMNS)]
            # Not over a unit that is in the slot: what the pass writes into
            # its record and what an effect writes into the tile then have no
            # order on the host, which syncs once a pass.
            if step % EXPLODE == EXPLODE // 2 and (conflict or not used_unit(sides, column // 32)):
                place = (64 << 8 | 0x80) << 16 | column << 8 | 0x80
                sides.call('explosion_start', [step // EXPLODE % 20, place, 500, 0], limit=50_000_000)
            row = host_row(sides)
            for turn in range(1, TEAM_PASSES if teams else 1):
                sides.call('team_update_all', [], limit=50_000_000)
                clocks(sides, now + turn * TEAM_TICKS)
            for name in PASSES:
                dos, host = sides.call(name, [], limit=50_000_000)
                if dos != host:
                    record['difference'] = 'step %d %s: result %r, %r' % (step, name, dos, host)
                    return record
                record['calls'] += 1
        except core.DosStop as error:
            record['stopped'] = 'step %d: %s' % (step, error)
            return record
        # steps in which the passes of the host wrote into the row
        record['row64'] += host_row(sides) != row
        if sync:
            row64(sides)        # the next turn would do it first; nothing lies between
        found, _ = sides.differences()
        found = compared(sides, found)
        if found:
            record['difference'] = 'step %d: %r' % (step, found[:4])
            return record
        record['steps'] += 1
        after = picture(sides)
        record['moved'] += after != before
        before = after
    record['units'] = (len(start[0]), len(before[0]))
    return record


def run(shared, chosen, steps, jobs=None, each=None, **options):
    """{state: record}, one child process for each state."""
    sides = core.Sides(shared, json.loads((core.WORK / 'types.json').read_text()))
    files = real.Files()
    sides.reset()
    pristine = sides.save()
    sides.plant(files.stubs())
    jobs = jobs or slots.AT_ONCE
    pending, out = {}, {}
    slots.own()

    def reap():
        pid, status = os.wait()
        key, path = pending.pop(pid)
        if os.WIFSIGNALED(status):
            out[key] = {'steps': 0, 'calls': 0, 'difference': None, 'moved': 0, 'row64': 0,
                        'stopped': 'host side died: %s' % signal.Signals(os.WTERMSIG(status)).name}
            if path.exists():
                out[key] = dict(json.loads(path.read_text()), stopped=out[key]['stopped'])
        else:
            out[key] = json.loads(path.read_text())
        path.unlink(missing_ok=True)
        if each:        # as they come, so that a run cut short leaves them
            each(key, out[key])

    for number, state in enumerate(chosen):
        path = core.WORK / ('steps.%d.json' % number)
        path.unlink(missing_ok=True)
        pid = os.fork()
        if not pid:
            core.no_core()
            with slots.one():
                record = mission(sides, files, pristine, state, steps, options)
            path.write_text(json.dumps(record))
            os._exit(0)
        pending[pid] = (state, path)
        while len(pending) >= jobs:
            reap()
    while pending:
        reap()
    return {key: out[key] for key in chosen}


def line(key, record):
    text = '%s: %4d steps %5d passes equal' % (name_of(key), record['steps'], record['calls'])
    if record.get('units'):
        text += ', units %d -> %d, state of units or structures changed in %d steps, row 64 written in %d' % (
            *record['units'], record['moved'], record['row64'])
    if 'teams' in record:
        text += '\n    %d units for the teams; %s' % (record['manned'], ', '.join(
            '%s %d' % (name.replace('team_', ''), count) for name, count in sorted(record['teams'].items())))
    if record.get('wild'):
        text += ', %d stopped scripts loaded as a position outside the program' % record['wild']
    for name in ('difference', 'stopped'):
        if record.get(name):
            text += '\n    %s: %s' % (name, record[name][:600])
    return text


def missions(files):
    """Every mission of the game's files."""
    return [(l, n) for l in 'HAO' for n in range(1, 23) if 'SCEN%s%03d.INI' % (l, n) in files.files]


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('-s', type=int, default=200, help='steps of each state')
    parser.add_argument('-j', type=int, help='processes')
    parser.add_argument('--build', action='store_true')
    parser.add_argument('--saves', action='store_true', help='the arguments are saved games')
    parser.add_argument('--no-sync', action='store_true', help='leave R3 out: differences are to be expected')
    parser.add_argument('--conflict', action='store_true',
                        help='explode over units in slots 0 and 1 too: the lag of R3 can then show')
    parser.add_argument('--teams', action='store_true', help='units for the teams and more turns for their script')
    parser.add_argument('--screen', action='store_true',
                        help='saved games with pages and fonts: a palace of the player draws its panel')
    parser.add_argument('--reached', action='store_true',
                        help='write reached.json: the functions that ran (slower)')
    parser.add_argument('mission', nargs='*', help='pairs like H 1; none: every mission')
    options = parser.parse_args()
    if options.build or not (core.WORK / 'game.so').exists():
        core.build()
    shared = diff.variant('game_repaired.so', diff.REPAIRS) if diff.REPAIRS else core.WORK / 'game.so'
    if options.saves:
        chosen = [('save', str(path), str(Path(path).resolve())) for path in options.mission]
    else:
        chosen = list(zip(options.mission[::2], map(int, options.mission[1::2]))) or missions(real.Files())
    start = time.time()
    records = run(shared, chosen, options.s, jobs=options.j, reached=options.reached, sync=not options.no_sync,
                  conflict=options.conflict, teams=options.teams, screen=options.screen, each=lambda key, record: print(line(key, record), flush=True))
    if options.reached:
        names = sorted(set().union(*(r.get('reached', ()) for r in records.values())))
        which = '-saves' if options.saves else '-teams' if options.teams else ''
        (core.WORK / ('reached%s.json' % which)).write_text(json.dumps(names))
    bad = sum(bool(r['difference'] or r['stopped']) for r in records.values())
    print('function_diff_steps: %d states, %d loaded, %d passes equal, row 64 written in %d steps, '
          '%d with a difference or a stop, %.0f s' % (
              len(records), sum(r.get('loaded', 0) for r in records.values()),
              sum(r['calls'] for r in records.values()), sum(r.get('row64', 0) for r in records.values()),
              bad, time.time() - start))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
