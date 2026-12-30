#!/usr/bin/env python3
"""How long units of Classic 1.0.7 take from one tile to another, measured in
the original program itself, under the emulator. Writes travel.inc, which
travel.c compares Enhanced with.

  python3 tests/native/enhanced/travel_reference.py [OUT]

It needs what function_diff.py needs with DIFF_VERSION=v107, and its shared
object in DUNE2_PORT_BUILD. In a mission without its units and buildings one
unit is put down and gets the order of the player to move, as the click on the
map gives it (ui/widggame.c). Then unit_update_all runs for each tick of the
clock, with the view on the unit: away from it the original lets a script do
only little. The ticks count from the order until the unit stands on the goal.

A line of travel.inc:
  type, ground (or -1), landscape, from, to (y * 64 + x), facing, ticks, steps
Ground: the whole map is of that kind. Landscape: that of the number."""
import json
import os
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

os.environ['DIFF_VERSION'] = 'v107'
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'dos'))
import function_diff_core as core  # noqa: E402
import function_diff_real as real  # noqa: E402

# The types of Enhanced in its order, by their numbers in the original.
TYPES = {name: number for name, number in zip(
    'INFANTRY TROOPERS SOLDIER TROOPER LAUNCHER DEVIATOR TANK SIEGE_TANK DEVASTATOR SONIC_TANK TRIKE RAIDER_TRIKE '
    'QUAD HARVESTER MCV'.split(), (2, 3, 4, 5, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17))}
FOOT = ('INFANTRY', 'TROOPERS', 'SOLDIER', 'TROOPER')
GROUNDS = ('SAND PARTIAL_ROCK DUNE PARTIAL_DUNE ROCK MOSTLY_ROCK MOUNTAIN PARTIAL_MOUNTAIN SPICE THICK_SPICE').split()
MOVE, TILE, LONGEST = 1, 1, 40000       # ACTION_MOVE, REFERENCE_TILE, ticks
STEPS = 8


def cases():
    out = []
    for name in TYPES:
        for ground, kind in enumerate(GROUNDS):
            if 'MOUNTAIN' in kind and name not in FOOT:
                continue
            for to, facing in (((20 + STEPS, 20), 64), ((20 + STEPS, 20 + STEPS), 96)):
                out.append((name, ground, 0, 20 * 64 + 20, to[1] * 64 + to[0], facing))
        out.append((name, 0, 0, 20 * 64 + 20, 20 * 64 + 20 + STEPS, 192))       # it has to turn round
    ways = [(10, 12, 40, 20), (50, 50, 30, 14), (12, 50, 44, 46), (30, 8, 34, 54), (54, 10, 8, 30)]
    for seed in (1, 1165, 2189, 12345):
        for x, y, to_x, to_y in ways:
            for name in ('TROOPERS', 'TANK', 'TRIKE', 'HARVESTER'):
                out.append((name, -1, seed, y * 64 + x, to_y * 64 + to_x, 0))
    return out


class Original:
    def __init__(self):
        shared = core.WORK / 'game.so'
        self.sides = sides = core.Sides(shared, json.loads((core.WORK / 'types.json').read_text()))
        self.files = real.Files()
        sides.reset()
        sides.plant(self.files.stubs())
        real.load(sides, self.files, 22, 1, finish=True)
        assert self.number('game_speed') == 2 and self.number('player_house') == 1
        self.element = next(r for r in sides.regions if r.name == 'unit_pool').element
        for slot in range(102):
            if self.unit(slot, 'flags') & 1:
                sides.call('unit_remove', [('region', 'unit_pool', slot)], limit=50_000_000)
        offset, segment = struct.unpack('<HH', sides.dos_bytes(sides.public['stamp_images'], 4))
        icons = 16 * segment + offset
        first = struct.unpack('<H', sides.dos_bytes(icons + 18, 2))[0]
        self.images = struct.unpack('<81H', sides.dos_bytes(icons + 2 * first, 162))
        self.ground = {}
        for image in reversed(self.images):
            self.tiles([image] * 4096)
            self.ground[sides.call('Terrain_Type', [1000])[0]] = image
        self.empty = sides.save_now()

    def number(self, name, size=2):
        return int.from_bytes(self.sides.dos_bytes(self.sides.public[name], size), 'little')

    def unit(self, slot, field):
        at, kind = self.sides.types.field(self.element, field)
        return int.from_bytes(self.sides.get('unit_pool', slot)[at:at + self.sides.types.dos_size(kind)], 'little')

    def tiles(self, images):    # uncovered, and nothing on them
        self.sides.fill('map_records', b''.join(struct.pack('<HBB', image, 8, 0) for image in images))

    def closed(self, tile, foot):
        kind = self.sides.call('Terrain_Type', [tile])[0]
        return kind in (6, 7) and not foot

    def travel(self, case):
        """(ticks, tiles), or None where the way is closed."""
        name, ground, seed, start, goal, facing = case
        sides = self.sides
        sides.restore(self.empty)
        if ground >= 0:
            self.tiles([self.ground[ground]] * 4096)
        else:
            sides.call('map_generate', [seed], limit=200_000_000)
            region = next(r for r in sides.regions if r.name == 'map_records')
            self.tiles([word & 511 for word, in struct.iter_unpack('<H2x', sides.dos_bytes(region.dos, 4 * 4096))])
            if self.closed(start, name in FOOT) or self.closed(goal, name in FOOT):
                return None
        place = (start // 64 << 8 | 0x80) << 16 | start % 64 << 8 | 0x80
        made, _ = sides.call('unit_create', [0xffff, TYPES[name], 1, place, facing], limit=50_000_000)
        slot, unit = made[2], ('region', 'unit_pool', made[2])
        order = sides.call('reference_make', [goal, TILE])[0]
        sides.call('unit_set_action', [unit, MOVE])
        sides.call('unit_set_goal', [unit, order])
        begin = max(self.number('clock_game_ticks', 4), 1000) + 100
        tile, steps = start, 0
        for ticks in range(1, LONGEST):
            for clock in ('clock_game_ticks', 'clock_ui_ticks'):
                sides.set_int(clock, begin + ticks, 4)
            sides.set_int('view_wanted', max(0, tile // 64 - 5) * 64 + max(0, tile % 64 - 7))
            sides.call('unit_update_all', [], limit=50_000_000)
            at = self.unit(slot, 'position')
            if at & 0xff00ff == 0x800080:       # in the middle of a tile
                here = (at >> 24) * 64 + (at >> 8 & 63)
                steps += here != tile
                tile = here
                if tile == goal:
                    return ticks, steps
            if ticks > 3000 and not self.unit(slot, 'target_move') and not self.unit(slot, 'destination'):
                return None     # it gave up
        return None


original = None


def measure(chunk):
    global original
    core.no_core()
    if not original:
        original = Original()
    return [(case, original.travel(case)) for case in chunk]


def save_now(sides):
    """The state as it is, for restore()."""
    before = sides.dos_saved, sides.host_saved, sides.code_saved
    sides.dos_saved = [bytes(sides.m.uc.mem_read(a, n)) for a, n in sides.dos_spans]
    state = sides.save()
    sides.dos_saved, sides.host_saved, sides.code_saved = before
    return state


core.Sides.save_now = save_now

if __name__ == '__main__':
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).with_name('travel.inc')
    todo = cases()
    results = {}
    with ProcessPoolExecutor(int(os.environ.get('DUNE2_JOBS', 8))) as pool:
        for part in pool.map(measure, [todo[i::64] for i in range(64)]):
            results.update(part)
    lines = ['{UNIT_%s, %d, %d, %d, %d, %d, %d, %d},' % (*case, *results[case]) for case in todo if results[case]]
    out.write_text('\n'.join(lines) + '\n')
    print('%d journeys, %d without a way or given up' % (len(lines), len(todo) - len(lines)))
