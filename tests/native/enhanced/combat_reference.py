#!/usr/bin/env python3
"""How units and turrets of Classic 1.0.7 fight, measured in the original
program itself, under the emulator. Writes combat.inc, which combat.c compares
Enhanced with.

  python3 tests/native/enhanced/combat_reference.py [OUT]

It needs what travel_reference.py needs and uses its mission without units, all
of the map sand (rock for buildings), with the attack order of the player.

  SHOTS(type, x, y, hit points, first, hits, damage)
    in TIME ticks, at a target x, y tiles away that does nothing: the ticks
    until the first hit, the hits, and what they took off
  TURRET(type, x, y, first, hits, damage)
  BREAK(type, building, x, ticks)     x: tiles to the east of it
  DUEL(type, other, x, wins, ticks)   of 256 for the first one
Those with chance in them are the mean of many with other random numbers."""
import os
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from economy_reference import AT, BUILDINGS, LARGEST, ROCK, UNITS, WIDE, Economy, core  # noqa: E402

TIME = 3000
SAND = 0
ATTACK, STOP = 0, 7             # ACTION_ATTACK, ACTION_STOP
TILE, UNIT, STRUCTURE = 1, 2, 3 # REFERENCE_...
MUCH = 30000                    # hit points, more than anybody takes
RANGE = {'INFANTRY': 2, 'TROOPERS': 5, 'SOLDIER': 2, 'TROOPER': 5, 'LAUNCHER': 9, 'TANK': 4, 'SIEGE_TANK': 5,
         'DEVASTATOR': 5, 'SONIC_TANK': 8, 'TRIKE': 3, 'RAIDER_TRIKE': 3, 'QUAD': 3}
POINTS = {'INFANTRY': 50, 'TROOPERS': 110, 'LAUNCHER': 100, 'SIEGE_TANK': 300, 'DEVASTATOR': 400, 'TRIKE': 100}
DUELS = [('TANK', 'TANK'), ('TANK', 'QUAD'), ('TANK', 'SIEGE_TANK'), ('QUAD', 'TRIKE'), ('TROOPERS', 'QUAD'),
         ('INFANTRY', 'TROOPERS'), ('SOLDIER', 'TROOPER'), ('SIEGE_TANK', 'DEVASTATOR'), ('TROOPERS', 'TANK'),
         ('LAUNCHER', 'TANK'), ('SONIC_TANK', 'SIEGE_TANK')]
WEST = AT - 3


class Combat(Economy):
    def begin(self, ground, seed=1):
        super().begin(ground)
        self.sides.set_int('random_generator_state', (seed * 0x9e3779b1 & 0xffffff) + 1, 4)

    def soldier(self, name, owner, tile, facing=0, points=0):
        place = (tile // 64 << 8 | 0x80) << 16 | tile % 64 << 8 | 0x80
        made, _ = self.sides.call('unit_create', [0xffff, UNITS[name], owner, place, facing], limit=50_000_000)
        slot = made[2]
        self.write('unit_pool', slot, 'seen', 0xff)
        if points:
            self.write('unit_pool', slot, 'hitpoints', points)
        return slot

    def attack(self, slot, index, kind):
        unit = 'region', 'unit_pool', slot
        self.sides.call('unit_set_action', [unit, ATTACK])
        self.sides.call('unit_set_target', [unit, self.sides.call('reference_make', [index, kind])[0]])

    def hits(self, slot, *work):
        """(first, how many, damage) of what hits the unit."""
        first = count = 0
        begin, left, tile = self.now, MUCH, self.of('unit_pool', slot, 'position')
        while self.now < begin + TIME:
            self.tick(*work)
            now = self.of('unit_pool', slot, 'hitpoints')
            if now != left:
                first = first or self.now - begin
                count += 1
                left = now
        assert self.of('unit_pool', slot, 'position') == tile
        return first, count, MUCH - left

    def victim(self, x, y):
        slot = self.soldier('MCV', 0, WEST + y * 64 + x, points=MUCH)
        self.sides.call('unit_set_action', [('region', 'unit_pool', slot), STOP])
        return slot

    def shots(self, name, x, y, points, seed):
        self.begin(SAND, seed)
        slot, target = self.soldier(name, 1, WEST, points=points), self.victim(x, y)
        self.attack(slot, target, UNIT)
        return self.hits(target, 'unit_update_all')

    def turret(self, name, x, y, seed):
        self.begin(ROCK, seed)
        self.build(name, WEST)
        return self.hits(self.victim(x, y), 'unit_update_all', 'structure_update_all')

    def breaks(self, name, building, x, seed):
        self.begin(ROCK, seed)
        if building == 'WALL':
            self.build('CONSTRUCTION_YARD', AT - 2)
            self.sides.call('structure_create', [0xffff, BUILDINGS.index('WALL'), 1, AT], limit=50_000_000)
            wall, slot, edge = self.sides.call('Terrain_Type', [AT])[0], None, 0
        else:
            slot, edge = self.build(building, slabs=9), WIDE[LARGEST.get(building, 4)] - 1
        unit = self.soldier(name, 0, AT + edge + x, 192)
        self.attack(unit, AT if slot is None else slot, TILE if slot is None else STRUCTURE)
        begin = self.now
        while self.now < begin + 40000:
            self.tick('unit_update_all', 'structure_update_all')
            if slot is None and self.sides.call('Terrain_Type', [AT])[0] != wall:
                return self.now - begin,
            if slot is not None and not self.of('structure_pool', slot, 'hitpoints'):
                return self.now - begin,
        raise SystemExit('%s: %s stands' % (name, building))

    def duel(self, name, other, x, seed):
        self.begin(SAND, seed)
        one, two = self.soldier(name, 1, WEST, 64), self.soldier(other, 0, WEST + x, 192)
        self.attack(one, two, UNIT)
        self.attack(two, one, UNIT)
        begin = self.now
        while self.now < begin + 30000:
            self.tick('unit_update_all')
            if not self.of('unit_pool', two, 'hitpoints'):
                return 256, self.now - begin
            if not self.of('unit_pool', one, 'hitpoints'):
                return 0, self.now - begin
        raise SystemExit('%s and %s fight for ever' % (name, other))


combat = None


def measure(case):
    global combat
    core.no_core()
    if not combat:
        combat = Combat()
    kind, *rest = case
    return case, getattr(combat, kind)(*rest)


def many(name, x):
    return 1 if name != 'LAUNCHER' else 96 if x == 9 else 24


def cases():
    out = []
    for name, tiles in RANGE.items():
        ways = [(d, 0) for d in range(1, tiles + 3)] + [(d, d) for d in range(1, tiles * 2 // 3 + 1, 2)] + [(1, 2)]
        for x, y in ways:
            out.append([('shots', name, x, y, 0, seed) for seed in range(many(name, x))])
        if name in POINTS:      # half of them or less: no second shot, and slower
            out.append([('shots', name, 2, 0, POINTS[name] // 2, 0)])
    for name, tiles in (('TURRET', 5), ('ROCKET_TURRET', 8)):
        for x, y in [(d, 0) for d in range(1, tiles + 1)] + [(2, 2), (0, 3), (3, 1)]:
            out.append([('turret', name, x, y, seed) for seed in range(4)])
    for name, building, x in (('TANK', 'WINDTRAP', 3), ('TANK', 'HEAVY_FACTORY', 1), ('SIEGE_TANK', 'REFINERY', 4),
                              ('QUAD', 'SILO', 2), ('TROOPERS', 'BARRACKS', 4), ('DEVASTATOR', 'OUTPOST', 5),
                              ('SONIC_TANK', 'WINDTRAP', 4)):
        out.append([('breaks', name, building, x, 0)])
    out += [[('breaks', 'LAUNCHER', 'WINDTRAP', 7, seed) for seed in range(16)],
            [('breaks', 'TANK', 'WALL', 3, seed) for seed in range(200)],
            [('breaks', 'QUAD', 'WALL', 2, seed) for seed in range(200)]]
    out += [[('duel', *pair, 6, seed) for seed in range(32)] for pair in DUELS]
    return out


def line(group, results):
    kind, *rest = group[0]
    mean = [round(sum(column) / len(group)) for column in zip(*(results[case] for case in group))]
    text = ', '.join(map(str, mean))
    if kind == 'shots':
        return 'SHOTS(UNIT_%s, %d, %d, %d, %s)' % (*rest[:4], text)
    if kind == 'turret':
        return 'TURRET(BUILDING_%s, %d, %d, %s)' % (*rest[:3], text)
    if kind == 'breaks':
        return 'BREAK(UNIT_%s, BUILDING_%s, %d, %s)' % (*rest[:3], text)
    return 'DUEL(UNIT_%s, UNIT_%s, %d, %s)' % (*rest[:3], text)


if __name__ == '__main__':
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).with_name('combat.inc')
    groups = cases()
    todo = [case for group in groups for case in group]
    if len(sys.argv) > 2:       # to try a part of them
        groups = [g for g in groups if sys.argv[2] in str(g[0])]
        todo = [case for group in groups for case in group]
    with ProcessPoolExecutor(int(os.environ.get('DUNE2_JOBS', 14))) as pool:
        results = dict(pool.map(measure, todo))
    out.write_text('\n'.join(line(group, results) for group in groups) + '\n')
    print('%d lines of %d fights' % (len(groups), len(todo)))
