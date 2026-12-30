#!/usr/bin/env python3
"""The values of Enhanced against the tables of Classic 1.0.7 in
src/dune2-v107/game (strudata.c, unitdata.c, globals.c).

  python3 tests/native/enhanced/values_check.py ENHANCED_ECONOMY_CHECKS

What differs on purpose stands in CHANGED here and in ENHANCED.md."""
import re
import subprocess
import sys
from pathlib import Path

GAME = Path(__file__).resolve().parents[3] / 'src/dune2-v107/game'
HOUSES = 'HARKONNEN', 'ATREIDES', 'ORDOS'
SIZES = {'1X1': (1, 1), '2X2': (2, 2), '3X2': (3, 2), '3X3': (3, 3)}
MOVEMENTS = 'FOOT', 'TRACKED', 'HARVESTER', 'WHEELED', 'WINGED'
# A saboteur has no weapon here: it blows itself up (combat.c, palace()).
CHANGED = {('SABOTEUR', 'shot'): 1, ('SABOTEUR', 'range'): 2, ('SABOTEUR', 'damage'): 2,
           ('SABOTEUR', 'reload'): 270}    # (row, column): value in Classic
# As ShotType of rules.h. How shots fly and what turrets do does not stand in a
# table: combat.c compares that with fights in Classic.
SHOTS = 'NO_PROJECTILE', 'UNIT_BULLET', 'UNIT_ROCKET', 'UNIT_TURRET_ROCKET', 'UNIT_GROCKET', 'UNIT_MINIROCKET', \
    'UNIT_SONIC_BLAST'
# Nobody can build a construction yard, for which Classic has a need that is
# never met; only it and the starport sell what a list does not name.
# What the starport sells stands in the missions.
SKIPPED = {('CONSTRUCTION_YARD', 'needs'), ('CONSTRUCTION_YARD', 'houses'), ('STARPORT', 'products')}
# In the order of rules.h. The names there are those that the player reads.
LAST = 'SABOTEUR', 'CARRYALL', 'THOPTER'
NAMES = {'THOPTER': 'ORNITHOPTER'}


def rows(name, start, head):
    """{name: the cells of its row}, a list in braces being one cell."""
    text = (GAME / name).read_text(errors='replace')
    text = text[text.index(start):]
    parts = re.split(head, text[:text.index('\n};') if '\n};' in text else None])
    out = {}
    for title, body in zip(parts[1::2], parts[2::2]):
        body = re.sub(r'"(\\.|[^"])*"', 'text', re.sub(r'/\*.*?\*/', '', body, flags=re.S))
        body = body[body.index('{') + 1:]
        cells, depth, cell = [], 0, ''
        for c in body:
            if c in ')}' and not depth:
                break
            depth += (c in '({') - (c in ')}')
            if c == ',' and not depth:
                cells.append(' '.join(cell.split()))
                cell = ''
            else:
                cell += c
        out[title] = cells + [' '.join(cell.split())]
    return out


def mask(cell, names):
    return sum(1 << names.index(n) for n in re.findall(r'STRUCTURE_(\w+)', cell))


def houses(cell):
    allowed = {h for h in HOUSES if 'ALL' in cell or 'MAY_' + h in cell or 'H(HOUSE_%s)' % h in cell}
    allowed -= set(re.findall(r'~H\(HOUSE_(\w+)\)', cell))
    return sum(1 << i for i, h in enumerate(HOUSES) if h in allowed)


def main():
    buildings = rows('strudata.c', 'structure_types[STRUCTURE_TYPES]', r'/\* \d+: STRUCTURE_(\w+) \*/')
    units = rows('unitdata.c', 'unit_types[UNIT_TYPES]', r'/\* UNIT_(\w+) \*/')
    names = list(buildings)
    mine = {'building': [], 'unit': [], 'ground': [], 'worm': []}
    for line in subprocess.run([sys.argv[1], 'values'], check=True, capture_output=True, text=True).stdout.splitlines():
        kind, _, rest = line.split(' ', 2)
        mine[kind].append(rest)
    assert len(names) == len(mine['building']) == 19
    wrong = compared = 0

    def compare(row, columns, values, original):
        nonlocal wrong, compared
        assert len(columns) == len(values) == len(original), (row, columns, values, original)
        for column, value, other in zip(columns, values, original):
            if (row, column) in SKIPPED:
                continue
            compared += 1
            if other != CHANGED.get((row, column), value):
                wrong += 1
                print('%s, %s: %s, in Classic %s' % (row, column, value, other))

    for name, line in zip(names, mine['building']):
        r = buildings[name]
        columns = 'hitpoints sight cost time level storage power width height needs houses priority survivor products'.split()
        values = line.split(' ', 13)
        made = {n.upper().replace(' ', '_') for n in re.findall(r'(?:Raider |Siege |Sonic )?\w+', ''.join(values[13:]))}
        products = {NAMES.get(n, n) for n in re.findall(r'UNIT_(\w+)', r[27])}
        if 'TRIKE' in products:
            products.add('RAIDER_TRIKE')        # what Ordos gets for it
        width, height = SIZES[r[24].replace('LAYOUT_', '')]
        original = [*map(int, (r[6], r[7], r[9], r[10], r[14], r[22], r[23])), width, height, mask(r[12], names),
                    houses(r[20]), int(r[18]) + int(r[19]), int(r[5]), products]
        compare(name, columns, [*map(int, values[:13]), made], original)
    kinds = [n for n in units if n not in LAST][:len(mine['unit']) - len(LAST)] + [*LAST]
    for name, line in zip(kinds, mine['unit']):
        r = units[name]
        values = line.split(' ', 17)
        assert values[17].upper().replace(' ', '_') == NAMES.get(name, name), (values, name)
        movement = next(i for i, cell in enumerate(r) if cell.startswith('MOVEMENT_'))
        original = [*map(int, (r[6], r[7], r[9], r[10], r[movement + 2], r[movement + 3], r[14])),
                    mask(r[12], names), houses(r[20]), int(r[18]) + int(r[19]), int(r[5]),
                    SHOTS.index(r[40]), int(r[37]), int(r[38]),
                    # The time to reload is counted double in one byte, in steps of 3 ticks.
                    (2 * int(r[36]) & 255) * 3, 'TYPE_TURRET' in r[4], 'TRAIT_FIRES_TWICE' in r[23]]
        compare(name, 'hitpoints sight cost time speed turn level needs houses priority survivor '
                      'shot range damage reload turret twice'.split(), [*map(int, values[:17])], original)
    worm = units['SANDWORM']
    movement = next(i for i, cell in enumerate(worm) if cell.startswith('MOVEMENT_'))
    load = re.search(r'UNIT_SANDWORM\) unit->load = (\d+)', (GAME / 'unitpool.c').read_text(errors='replace'))
    compare('SANDWORM', ('hitpoints', 'speed', 'prey'), [int(v) for v in mine['worm'][0].split()],
            [int(worm[6]), int(worm[movement + 2]), int(load[1])])
    text = (GAME / 'globals.c').read_text(errors='replace')
    text = text[text.index('Landscape landscapes['):]
    grounds = re.findall(r'/\* ([a-z ]+) \*/\s*\{([\d, ]+)\},\s*([\d, ]+),', text)
    # A destroyed wall is a mark on the ground here, no ground of its own.
    grounds = [row for row in grounds if row[0] != 'destroyed wall']
    assert len(grounds) == len(mine['ground'])
    for (name, speeds, flags), line in zip(grounds, mine['ground']):
        compare(name, [*MOVEMENTS, 'worm', 'rough', 'buildable'], [int(v) for v in line.split()],
                [int(v) for v in speeds.split(',')[:len(MOVEMENTS) + 1]] + [int(v) for v in flags.split(',')[:2]])
    print('%d values compared, %d differ' % (compared, wrong))
    print('FAIL' if wrong else 'PASS')
    return bool(wrong)


if __name__ == '__main__':
    sys.exit(main())
