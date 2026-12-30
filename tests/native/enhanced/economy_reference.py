#!/usr/bin/env python3
"""What building and harvesting take in Classic 1.0.7, measured in the original
program itself, under the emulator. Writes economy.inc, which economy.c
compares Enhanced with.

  python3 tests/native/enhanced/economy_reference.py [OUT]

It needs what travel_reference.py needs, whose mission without units it uses,
here without buildings too. All of it is for the player's house, Atreides
(Ordos and Harkonnen for what only they make).

  PRODUCT(factory, product, hit points of the factory, ticks, credits)
  PLACE(type, tiles without a slab, hit points)
  MEND(unit, its hit points, those of the repair facility, ticks, credits)
  UNLOAD(load, hit points of the refinery, ticks, credits)
  HARVEST(ticks, tiles)
The last two: a harvester inside until it is out again, and one on a field of
thick spice from its first spice until it is full, on how many tiles; the mean
of 256 with different random numbers."""
import os
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from travel_reference import Original, core  # noqa: E402

BUILDINGS = ('SLAB SLAB4 PALACE LIGHT_FACTORY HEAVY_FACTORY HI_TECH IX WOR CONSTRUCTION_YARD WINDTRAP BARRACKS '
             'STARPORT REFINERY REPAIR WALL TURRET ROCKET_TURRET SILO OUTPOST').split()
LARGEST = {'SLAB': 1, 'WALL': 1, 'TURRET': 1, 'ROCKET_TURRET': 1, 'PALACE': 9, 'STARPORT': 9, 'HEAVY_FACTORY': 6,
           'HI_TECH': 6, 'REFINERY': 6, 'REPAIR': 6}
WIDE = {1: 1, 4: 2, 6: 3, 9: 3}
MADE = {'LIGHT_FACTORY': ('TRIKE', 'QUAD'), 'BARRACKS': ('SOLDIER', 'INFANTRY'), 'WOR': ('TROOPER', 'TROOPERS'),
        'HEAVY_FACTORY': 'TANK LAUNCHER SIEGE_TANK HARVESTER MCV SONIC_TANK DEVIATOR DEVASTATOR'.split()}
UNITS = {name: number for name, number in zip(
    'INFANTRY TROOPERS SOLDIER TROOPER LAUNCHER DEVIATOR TANK SIEGE_TANK DEVASTATOR SONIC_TANK TRIKE RAIDER_TRIKE '
    'QUAD HARVESTER MCV'.split(), (2, 3, 4, 5, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17))}
ROCK, SPICE, SLAB = 4, 9, 10
HARVEST, STRUCTURE = 5, 2       # ACTION_HARVEST, REFERENCE_STRUCTURE
READY = 2
AT = 20 * 64 + 20


class Economy(Original):
    def __init__(self):
        super().__init__()
        sides = self.sides
        self.kind = {r.name: r.element for r in sides.regions}
        for slot in range(80):
            if self.of('structure_pool', slot, 'flags') & 1:
                sides.call('structure_free', [('region', 'structure_pool', slot)], limit=50_000_000)
        self.slab = self.number('slab_image')
        sides.set_int('credit_start_limit', 60000)
        self.empty = sides.save_now()

    def field(self, region, field):
        at, kind = self.sides.types.field(self.kind[region], field)
        return at, self.sides.types.dos_size(kind)

    def of(self, region, slot, field):
        at, size = self.field(region, field)
        return int.from_bytes(self.sides.get(region, slot)[at:at + size], 'little')

    def write(self, region, slot, field, value):
        at, size = self.field(region, field)
        self.sides.put_field(region, slot, at, value.to_bytes(size, 'little'))

    def begin(self, ground):
        self.sides.restore(self.empty)
        self.tiles([self.ground[ground]] * 4096)
        self.write('house_pool', 1, 'credits', 50000)
        self.now = max(self.number('clock_game_ticks', 4), 1000) + 100

    def tick(self, *work):
        self.now += 1
        for clock in ('clock_game_ticks', 'clock_ui_ticks'):
            self.sides.set_int(clock, self.now, 4)
        self.sides.set_int('view_wanted', AT - 5 * 64 - 7)
        for name in work:
            self.sides.call(name, [], limit=50_000_000)

    def build(self, name, tile=AT, slabs=0):
        """At the side of a construction yard, on so many tiles of slab."""
        if name != 'CONSTRUCTION_YARD':
            self.build('CONSTRUCTION_YARD', tile - 2)
            count = LARGEST.get(name, 4)
            wide = WIDE[count]
            images = [self.ground[ROCK]] * 4096
            for i in range(slabs):
                self.sides.put_field('map_records', tile + i // wide * 64 + i % wide, 0,
                                     self.slab.to_bytes(2, 'little'))
        made, _ = self.sides.call('structure_create', [0xffff, BUILDINGS.index(name), 1, tile], limit=50_000_000)
        assert made, name
        return next(slot for slot in range(79, -1, -1) if self.of('structure_pool', slot, 'flags') & 1
                    and self.of('structure_pool', slot, 'type') == BUILDINGS.index(name))

    def product(self, factory, product, share):
        self.begin(ROCK)
        slot = self.build(factory, slabs=9)
        number = BUILDINGS.index(product) if factory == 'CONSTRUCTION_YARD' else UNITS[product]
        points = self.of('structure_pool', slot, 'hitpoints') * share // 256
        self.write('structure_pool', slot, 'hitpoints', points)
        self.sides.call('structure_request', [('region', 'structure_pool', slot), number], limit=50_000_000)
        before = self.of('structure_pool', slot, 'countdown')
        begin, credits = 0, self.of('house_pool', 1, 'credits')
        for _ in range(40000):
            self.tick('structure_update_all')
            left = self.of('structure_pool', slot, 'countdown')
            if left != before and not begin:
                begin = self.now
            if not left:
                return points, self.now - begin + 30, credits - self.of('house_pool', 1, 'credits')
        raise SystemExit('%s: %s never ready' % (factory, product))

    def place(self, name, slabs):
        self.begin(ROCK)
        return self.of('structure_pool', self.build(name, slabs=slabs), 'hitpoints'),

    def mend(self, name, left, share):
        """A unit with left of 256 of its hit points in a repair facility."""
        self.begin(ROCK)
        slot = self.build('REPAIR', slabs=9)
        points = self.of('structure_pool', slot, 'hitpoints') * share // 256
        self.write('structure_pool', slot, 'hitpoints', points)
        made, _ = self.sides.call('unit_create', [0xffff, UNITS[name], 1, 25 << 24 | 0x80 << 16 | 0x1480, 0], limit=50_000_000)
        unit = made[2]
        worn = self.of('unit_pool', unit, 'hitpoints') * left // 256
        self.write('unit_pool', unit, 'hitpoints', worn)
        self.sides.call('unit_enter', [('region', 'unit_pool', unit), ('region', 'structure_pool', slot)], limit=50_000_000)
        before = self.of('structure_pool', slot, 'countdown')
        begin, credits = 0, self.of('house_pool', 1, 'credits')
        for _ in range(9000):
            self.tick('structure_update_all')
            now = self.of('structure_pool', slot, 'countdown')
            if now != before and not begin:
                begin = self.now
            if not now:
                return worn, points, self.now - begin + 30, credits - self.of('house_pool', 1, 'credits')
        raise SystemExit('%s: never repaired' % name)

    def harvester(self, tile, load):
        place = (tile // 64 << 8 | 0x80) << 16 | tile % 64 << 8 | 0x80
        made, _ = self.sides.call('unit_create', [0xffff, UNITS['HARVESTER'], 1, place, 0], limit=50_000_000)
        self.write('unit_pool', made[2], 'load', load)
        return made[2]

    def unload(self, load, share):
        """From the moment that the harvester is inside until it is out again."""
        self.begin(ROCK)
        slot = self.build('REFINERY', slabs=9)
        points = self.of('structure_pool', slot, 'hitpoints') * share // 256
        self.write('structure_pool', slot, 'hitpoints', points)
        unit = self.harvester(AT + 5 * 64, load)
        self.sides.call('unit_set_action', [('region', 'unit_pool', unit), 6])
        credits, inside = self.of('house_pool', 1, 'credits'), 0
        for _ in range(20000):
            self.tick('unit_update_all', 'structure_update_all', 'house_update_all')
            link = self.of('structure_pool', slot, 'link')
            if link == unit and not inside:
                inside = self.now
            if inside and link != unit:
                return points, self.now - inside, self.of('house_pool', 1, 'credits') - credits
        return None

    def harvest(self, seed):
        self.begin(SPICE)
        self.sides.set_int('random_generator_state', (seed * 0x9e3779b1 & 0xffffff) + 1, 4)
        unit = self.harvester(AT, 0)
        self.sides.call('unit_set_action', [('region', 'unit_pool', unit), HARVEST])
        begin, moves, tile = 0, 0, None
        for _ in range(60000):
            self.tick('unit_update_all')
            load = self.of('unit_pool', unit, 'load')
            here = self.of('unit_pool', unit, 'position') & 0x3f003f00
            moves += here != tile
            tile = here
            if load and not begin:
                begin = self.now
            if load >= 100:
                return self.now - begin, moves
        return None


economy = None


def measure(case):
    global economy
    core.no_core()
    if not economy:
        economy = Economy()
    kind, *rest = case
    return case, getattr(economy, kind)(*rest)


def cases():
    out = []
    for name in BUILDINGS:
        if name != 'CONSTRUCTION_YARD':
            out.append(('product', 'CONSTRUCTION_YARD', name, 256))
    for factory, units in MADE.items():
        out += [('product', factory, unit, 256) for unit in units]
    out += [('product', 'CONSTRUCTION_YARD', 'WINDTRAP', share) for share in (128, 170, 200)]
    out += [('product', 'HEAVY_FACTORY', 'TANK', share) for share in (64, 128, 230)]
    for name in BUILDINGS:
        if name not in ('SLAB', 'SLAB4', 'WALL', 'CONSTRUCTION_YARD'):
            count = LARGEST.get(name, 4)
            out += [('place', name, count - bare) for bare in range(count + 1)]
    out += [('mend', name, left, 256) for name in ('TRIKE', 'QUAD', 'TANK', 'SIEGE_TANK', 'HARVESTER') for left in (26, 128, 230)]
    out += [('mend', 'TANK', 26, share) for share in (64, 128, 230)]
    out += [('unload', load, share) for load in (100, 50, 7) for share in (256, 128)]
    out += [('harvest', seed) for seed in range(256)]
    return out


def line(case, result):
    kind, *rest = case
    if kind == 'product':
        factory, product, _ = rest
        what = ('BUILDING_' if factory == 'CONSTRUCTION_YARD' else 'UNIT_') + product
        return 'PRODUCT(BUILDING_%s, %s, %d, %d, %d)' % (factory, what, *result)
    if kind == 'place':
        return 'PLACE(BUILDING_%s, %d, %d)' % (rest[0], LARGEST.get(rest[0], 4) - rest[1], *result)
    if kind == 'mend':
        return 'MEND(UNIT_%s, %d, %d, %d, %d)' % (rest[0], *result)
    return 'UNLOAD(%d, %d, %d, %d)' % (rest[0], *result)


if __name__ == '__main__':
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).with_name('economy.inc')
    todo = cases()
    results = {}
    with ProcessPoolExecutor(int(os.environ.get('DUNE2_JOBS', 8))) as pool:
        results.update(pool.map(measure, todo))
    fields = [results[case] for case in todo if case[0] == 'harvest']
    lines = [line(case, results[case]) for case in todo if case[0] != 'harvest']
    lines.append('HARVEST(%d, %d)' % tuple(round(sum(column) / len(fields)) for column in zip(*fields)))
    out.write_text('\n'.join(lines) + '\n')
    print('%d lines, harvesters full after %d to %d ticks' % (
        len(lines), min(f[0] for f in fields), max(f[0] for f in fields)))
