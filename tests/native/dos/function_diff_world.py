"""The states function_diff.py starts from and the kinds of argument of its
table. A world has the four pools and the map in a block of both sides, filled
by the game's own allocation functions and then given random but plausible
fields."""
import random
import struct

import function_diff_core as core

POOLS = (('house_pool', 6), ('unit_pool', 102), ('structure_pool', 82), ('team_pool', 16),
         ('map_records', 4096))
AT = 0x91000            # DOS linear; the emulator's free memory
UNIT_TYPES, STRUCTURE_TYPES = 27, 19


def position(rng):
    """x in the low word, y in the high word; 256 units are a tile."""
    return rng.randrange(0, 64 * 256) | rng.randrange(0, 64 * 256) << 16


def tile_reference(rng):
    x, y = rng.randrange(64), rng.randrange(64)
    return 0xc000 | (2 * x + 1) | (y << 8) | 0x80


def reference(rng):
    kind = rng.randrange(5)
    if kind == 0:
        return 0
    if kind == 1:
        return 0x4000 | rng.randrange(102)
    if kind == 2:
        return 0x8000 | rng.randrange(79)
    if kind == 3:
        return tile_reference(rng)
    return 0x4000 | rng.randrange(40)


def point(rng):
    """A position that is often on the map and sometimes anything."""
    return position(rng) if rng.random() < 0.85 else rng.getrandbits(32)


VALUES = {
    'house': lambda rng: rng.randrange(6),
    'unit': lambda rng: rng.randrange(102) if rng.random() < 0.6 else rng.randrange(40),
    'struct': lambda rng: rng.randrange(82) if rng.random() < 0.5 else rng.randrange(20),
    'team': lambda rng: rng.randrange(16),
    'utype': lambda rng: rng.randrange(UNIT_TYPES),
    'stype': lambda rng: rng.randrange(STRUCTURE_TYPES),
    'tile': lambda rng: rng.randrange(4096),
    'pos': point,
    'onmap': position,
    'ref': reference,
}

POINTERS = {'&unit': ('unit_pool', 102), '&structure': ('structure_pool', 82), '&house': ('house_pool', 6),
            '&team': ('team_pool', 16), '&tile': ('map_records', 4096)}


SCRIPT_IMAGES = {'unit': 'unit_script', 'structure': 'build_script', 'team': 'team_script'}


def used(sides, pool, rng):
    """A slot of the pool, mostly one in use."""
    count = dict(POOLS)[pool]
    r = next(r for r in sides.regions if r.name == pool)
    size = sides.types.dos_size(r.element)
    data = sides.dos_bytes(r.dos, size * count)
    at = sides.types.field(r.element, 'used' if pool == 'team_pool' else 'flags')[0]
    slots = [i for i in range(count) if data[i * size + at] & 1]
    if pool == 'unit_pool':     # not the ones still to arrive, which have no place
        where = sides.types.field(r.element, 'position')[0]
        slots = [i for i in slots if data[i * size + where:i * size + where + 4] != b'\xff\xff\xff\xff'] or slots
    if slots and rng.random() < 0.85:
        return rng.choice(slots)
    slot = rng.randrange(count)
    if pool == 'unit_pool':
        where = sides.types.field(r.element, 'position')[0]
        if data[slot * size + where:slot * size + where + 4] == b'\xff\xff\xff\xff':
            return slots[0]
    return slot


def script_state(sides, kind, rng, small=False):
    """The state a script operation runs on: the current unit, structure and
    team, and a stack of parameters that are often meaningful values. Returns
    the pointer argument."""
    unit, structure, team = (used(sides, pool, rng) for pool in ('unit_pool', 'structure_pool', 'team_pool'))
    sides.point('script_unit', 'unit_pool', unit)
    sides.point('script_structure', 'structure_pool', structure)
    sides.point('script_team', 'team_pool', team)
    if kind == 'structure':
        sides.point('script_object', 'structure_pool', structure)
    else:
        sides.point('script_object', 'unit_pool', unit)
    pool, element = {'unit': ('unit_pool', unit), 'structure': ('structure_pool', structure),
                     'team': ('team_pool', team)}[kind]
    # what the update passes set for the current record
    sides.point_table('script_definition', 'unit_types', sides.get('unit_pool', unit)[2])
    sides.point_table('script_structure_type', 'structure_types', sides.get('structure_pool', structure)[2])
    if kind == 'structure':
        sides.point('house_current', 'house_pool', sides.get('structure_pool', structure)[8] % 6)
    # the state is the field `script` of the record, as in the program
    record = next(r for r in sides.regions if r.name == pool).element
    types = sides.types
    start = types.field(record, 'script')[0]
    inner = sides.pointees['struct Script']
    w = Writer(sides, pool, element)

    def put(field, value, index=0):
        at = start + types.field(inner, field)[0]
        size = 1 if field in ('stack_index', 'entry_marker') else 2
        w.data[at + index * size:at + index * size + size] = (value & (1 << 8 * size) - 1).to_bytes(size, 'little')

    put('result', rng.getrandbits(16))
    put('stack_index', rng.randrange(4, 9))
    put('entry_marker', 14)
    for i in range(15):
        choices = (0, 1, 2, 3, rng.randrange(5))
        if not small:
            choices += (rng.randrange(27), rng.randrange(256), reference(rng), tile_reference(rng))
        put('stack', rng.choice(choices), i)
    w.done()
    host = next(a for f, a, _, _ in types.records[record[1]][2] if f == 'script') + \
        next(a for f, a, _, _ in types.records[inner[1]][2] if f == 'image')
    sides.set_far_at(pool, element, start + types.field(inner, 'image')[0], host,
                     ('sym', SCRIPT_IMAGES[kind]))
    host = next(a for f, a, _, _ in types.records[record[1]][2] if f == 'script') + \
        next(a for f, a, _, _ in types.records[inner[1]][2] if f == 'instruction')
    sides.set_far_at(pool, element, start + types.field(inner, 'instruction')[0], host,
                     ('region', SCRIPT_IMAGES[kind] + '.data', 10))
    return ('region', pool, element, start)


INI = (b'; test\r\n[BASIC]\r\nSeed=353\r\nLose Flags = 4\r\nName=abc,def\r\n\r\n[MAP]\r\nField=1300,1510\r\n'
       b'Bloom=2409\r\nSeed=-12\r\n[UNITS]\r\nID038=Ordos,Soldier,256,1246,64,Ambush\r\n')


def team_state(sides, team, rng):
    """Give the team of a script what it has in a mission: a house, a kind of
    movement, limits, a centre, mostly a target near by and a place to gather,
    and units, of which some are on their way or attack already. Other units of
    the house belong to no team or to another one, so that there is somebody
    to recruit. One team in twelve stays as team_allocate leaves it."""
    if rng.random() < 1 / 12:
        return
    fields = lambda pool: next(r for r in sides.regions if r.name == pool).element
    types, unit_type = sides.types, sides.variables['unit_types'][2]
    at, kind = types.field(unit_type, 'movement')
    movement = [int.from_bytes(sides.dos_bytes(sides.public['unit_types'] + i * types.dos_size(unit_type) + at,
                                               types.dos_size(kind)), 'little') for i in range(UNIT_TYPES)]
    # units on the map; the others have the position -1
    where = types.field(fields('unit_pool'), 'position')[0]
    present = [i for i in range(102) if sides.get('unit_pool', i)[types.field(fields('unit_pool'), 'flags')[0]] & 1
               and sides.get('unit_pool', i)[where:where + 4] != b'\xff\xff\xff\xff']
    rng.shuffle(present)

    def near(place, tiles):
        """A position within so many tiles of the place, on the map."""
        return [max(0x100, min(0x3eff, place[i] + rng.randint(-tiles * 256, tiles * 256))) for i in (0, 1)]

    def packed(place):
        return place[0] | place[1] << 16

    def tile(place):
        return 0xc000 | 2 * (place[0] >> 8) + 1 | (place[1] >> 8) << 8 | 0x80

    # computer houses are allied: the enemy is the house of the player
    player = struct.unpack('<h', sides.dos_bytes(sides.public['player_house'], 2))[0]
    owner = rng.choice([h for h in range(6) if h != player]) if rng.random() < 0.9 else player
    moves = rng.choice((0, 1, 1, 2, 3, 3))
    fitting = [i for i in range(UNIT_TYPES) if movement[i] == moves]
    center = [rng.randrange(0x600, 0x3a00) for _ in range(2)]
    goal = near(center, rng.choice((4, 12, 30)))
    members = present[:rng.choice((0, 1, 2, 3, 5, 8))]
    others = present[len(members):len(members) + rng.randrange(8)]
    enemies = present[len(members) + len(others):]
    # units and buildings of the player that the houses have seen
    seen = [('unit_pool', i) for i in enemies[:rng.randrange(1, 6)]]
    seen += [('structure_pool', i) for i in rng.sample(range(20), rng.randrange(1, 5))]
    for pool, slot in seen:
        w = Writer(sides, pool, slot)
        place = near(goal, rng.choice((0, 3, 12)))
        w['position'] = packed(place) & (0xffffffff if pool == 'unit_pool' else 0xff00ff00)
        w['owner'] = player if rng.random() < 0.9 else rng.randrange(6)
        w['seen'] = rng.choice((255, 255, rng.getrandbits(8)))
        if pool == 'unit_pool':
            w['deviation'] = 0
        w.done()
    pick, (pool, slot) = rng.randrange(8), rng.choice(seen)
    target = 0 if not pick else tile(goal) if pick == 1 else (0x4000 if pool == 'unit_pool' else 0x8000) | slot
    if pick > 1:
        at = types.field(fields(pool), 'position')[0]
        goal = list(struct.unpack_from('<HH', sides.get(pool, slot), at))
    staging = rng.choice((0, 0, 2, near(goal, 6)))
    if isinstance(staging, list):
        staging = (staging[1] >> 8) << 6 | staging[0] >> 8
    for slot in members + others:
        w = Writer(sides, 'unit_pool', slot)
        w['owner'] = owner
        w['type'] = rng.choice(fitting) if slot in members or rng.random() < 0.8 else rng.randrange(UNIT_TYPES)
        w['team'] = team + 1 if slot in members else rng.choice((0, rng.randrange(1, 9)))
        w['position'] = packed(near(rng.choice((center, center, goal)), rng.choice((2, 6, 15))))
        w['action'] = rng.choice((0, 0, 1, 3, rng.randrange(14)))
        w['target_attack'] = rng.choice((target, target, 0, reference(rng)))
        w['target_move'] = rng.choice((0, 0, tile(goal), tile(near(center, 5)),
                                       0xc000 | (2 * (staging & 63) + 1) | (staging >> 6) << 8 | 0x80))
        w['deviation'] = rng.choice((0, 0, 0, 50))
        if rng.random() < 0.3:          # it attacks the target and stands still near it
            w['position'] = packed(near(goal, 4))
            w['action'], w['target_attack'], w['target_move'] = 0, target, 0
        w.done()
    for other in {team, *range(8)}:
        w = Writer(sides, 'team_pool', other)
        if other == team:
            w['owner'], w['kind'], w['members'] = owner, moves, len(members)
            w['minimum'] = max(0, len(members) + rng.randint(-2, 2))
            w['maximum'] = max(1, len(members) + rng.randint(-1, 4))
            w['action'], w['initial_action'] = rng.choice((0, 1, 2, 3, 3, 4)), rng.randrange(5)
            w['center'] = packed(near(center, 1))
            w['target'], w['staging_tile'] = target, staging
        else:           # one that gives units away, or not
            w['members'], w['minimum'] = rng.randrange(1, 6), rng.randrange(1, 6)
        w.done()


def extras(sides, blocks, rng):
    """Blocks that pointer arguments point into."""
    for name, element, count in (('string0', BYTE, 64), ('string1', BYTE, 64), ('string2', BYTE, 64),
                                 ('string3', BYTE, 64), ('scratch', BYTE, 1024), ('stream', WORD, 256), ('ini', BYTE, 512),
                                 ('words', WORD, 256)):
        blocks.add(name, element, count)
    for name, record, count in (('cursor', 'struct PoolSearch', 2), ('path', 'struct Path', 2),
                                ('widgets', 'struct Widget', 8), ('scroll', 'struct Scroll', 2),
                                ('entries', 'struct Entry', 40), ('orders', 'struct FactoryOrder', 4)):
        if record in sides.pointees:
            blocks.add(name, sides.pointees[record], count)


def string_argument(sides, choices, rng):
    text = rng.choice(choices.split('|')).replace('_', ' ').encode()
    name = 'string%d' % sides.strings        # each string argument has its own
    sides.strings += 1
    at = rng.randrange(0, 16)
    data = bytes(at) + text + b'\0'
    sides.fill(name, data + bytes(64 - len(data)))
    return ('region', name, at)


def effect_record(sides, rng, stamp):
    name = 'image_stamp_records' if stamp else 'effect_records'
    element = rng.randrange(4)
    words = [rng.choice((0, rng.randrange(16), rng.randrange(400))) | rng.randrange(16) << 12 for _ in range(256)]
    sides.fill('stream', struct.pack('<256H', *words))
    w = Writer(sides, name, element)
    w['deadline'] = rng.randrange(3000)
    w['owner'] = rng.randrange(6)
    w['cursor'] = rng.randrange(1, 16)
    # a place well inside the map, so that a footprint stays on it
    w['position'] = rng.randrange(2, 61) << 8 | 0x80 | (rng.randrange(2, 61) << 8 | 0x80) << 16
    if stamp:
        w['kind'] = rng.randrange(7)
        w['image_kind'] = rng.randrange(1, 11)
    else:
        w['index'] = element
        w['image'] = rng.randrange(300)
        w['dirty'] = rng.randrange(2)
    w.done()
    sides.set_pointer(name, element, 'stream', ('region', 'stream', rng.randrange(32)))
    return ('region', name, element)


def widget_list(sides, rng):
    order = list(range(8))
    rng.shuffle(order)
    for n, element in enumerate(order):
        w = Writer(sides, 'widgets', element)
        for field, kind, _, _ in ((f[0], f[2], f[1], f[3]) for f in sides.types.records[w.type[1]][2]):
            if kind[0] == 'i':
                w[field] = rng.choice((0, 1, rng.randrange(8), rng.getrandbits(8 * kind[1])))
        w['id'] = element + 1
        # A window of the table, a rectangle on the screen.
        w['parent'] = rng.randrange(8)
        w['x'], w['y'] = rng.randrange(8), rng.randrange(60)
        w['width'], w['height'] = 8 * rng.randrange(1, 8), rng.randrange(1, 40)
        for field in ('normal', 'selected', 'pressed'):
            w[field] = rng.choice((0, 1))
        w.done()
    for n, element in enumerate(order):
        sides.set_pointer('widgets', element, 'next',
                          ('region', 'widgets', order[n + 1]) if n < rng.randrange(2, 8) and n < 7 else None)
    return ('region', 'widgets', order[0])


def records(sides, name, rng):
    """Every number of every record of one of these regions, mostly small;
    pointers are null."""
    count = next(r for r in sides.regions if r.name == name).count
    for element in range(count):
        w = Writer(sides, name, element)
        for field, offset, kind, size in sides.types.records[w.type[1]][2]:
            if kind[0] == 'i':
                w[field] = rng.choice((0, 1, rng.randrange(100), rng.getrandbits(min(8 * kind[1], 32))))
        w.done()


def scroller(sides, rng):
    """A widget with a scroll bar record, each pointing at the other."""
    widget_list(sides, rng)
    records(sides, 'scroll', rng)
    w = Writer(sides, 'scroll', 0)
    w['total'] = rng.randrange(1, 100)
    w['page'] = rng.randrange(1, 40)
    w['position'] = rng.randrange(100)
    w.done()
    sides.set_pointer('scroll', 0, 'control', ('region', 'widgets', 0))
    sides.set_pointer('widgets', 0, 'data', ('region', 'scroll', 0))


def pointer(sides, token, rng):
    if token in ('0', 'null'):
        return None
    if token in ('&palette', '&colors'):
        sides.fill('scratch', bytes(rng.randrange(64 if token == '&palette' else 256) for _ in range(1024)))
        return ('region', 'scratch', 0)
    if token == '&sprite':      # one that sprite_files_load listed
        base = next(r for r in sides.regions if r.name == 'sprite_slot').dos
        found = []
        for i in range(354):
            off, seg = struct.unpack('<HH', sides.dos_bytes(sides.public['sprites'] + 4 * i, 4))
            if base <= seg * 16 + off < base + 0xfe00:
                found.append(seg * 16 + off - base)
        return ('region', 'sprite_slot', rng.choice(found))
    if token.startswith('s:'):
        return string_argument(sides, token[2:], rng)
    if token.startswith('&func:'):
        return ('func', token[6:])
    if token in ('&scratch', '&out'):
        sides.fill('scratch', bytes(rng.getrandbits(8) for _ in range(1024)))
        return ('region', 'scratch', 512 if token == '&out' else 0)
    if token == '&ini':
        sides.fill('ini', INI + bytes(512 - len(INI)))
        return ('region', 'ini', 0)
    if token in ('&effect', '&stamp'):
        return effect_record(sides, rng, token == '&stamp')
    if token == '&stream':
        effect_record(sides, rng, False)
        return ('region', 'stream', rng.randrange(32))
    if token == '&widget':
        return widget_list(sides, rng)
    if token.startswith('&button:'):
        import function_diff_window
        return function_diff_window.pointer(sides, token[8:], rng)
    if token == '&item':
        return ('region', 'widgets', rng.randrange(8))
    if token == '&source':
        # A cursor: the address of a pointer, here the steps field of the second path.
        sides.fill('scratch', bytes(rng.getrandbits(8) for _ in range(1024)))
        sides.set_pointer('path', 1, 'steps', ('region', 'scratch', rng.randrange(256)))
        return ('region', 'path', 1, sides.types.field(sides.pointees['struct Path'], 'steps')[0])
    if token == '&left':
        return ('region', 'words', rng.randrange(16))
    if token in ('&scrollbar', '&scroller'):
        scroller(sides, rng)
        return ('region', 'scroll', 0) if token == '&scrollbar' else ('region', 'widgets', 0)
    if token in ('&entries', '&orders', '&order'):
        records(sides, 'entries' if token == '&entries' else 'orders', rng)
        if token == '&order':
            return ('region', 'orders', rng.randrange(4))
        return ('region', token[1:], 0)
    if token == '&landtile':
        # While the map is made the first word of a tile is its kind of ground.
        element = next(r for r in sides.regions if r.name == 'map_records').element
        size = sides.types.dos_size(element)
        data = bytearray(sides.dos_bytes(next(r for r in sides.regions if r.name == 'map_records').dos, 4096 * size))
        tile = rng.randrange(4096)
        near = {(tile + dx + 64 * dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)}
        common = rng.choice((8, 9, None))
        for n in near:
            if 0 <= n < 4096:
                kind = common if common is not None and rng.random() < 0.7 else rng.randrange(15)
                sides.put('map_records', n, struct.pack('<H', kind) + bytes(data[n * size + 2:(n + 1) * size]))
        return tile
    if token == '&cursor':
        w = Writer(sides, 'cursor', 0)
        w['owner'] = rng.choice((-1, rng.randrange(6)))
        w['type'] = rng.choice((-1, rng.randrange(27)))
        w['index'] = rng.choice((-1, rng.randrange(40)))
        w.done()
        return ('region', 'cursor', 0)
    if token in ('&path', '&steps'):
        steps = [rng.randrange(8) for _ in range(rng.randrange(0, 20))] + [-1]
        data = struct.pack('<%db' % len(steps), *steps)
        sides.fill('scratch', data + bytes(128 - len(data)))
        if token == '&steps':
            return ('region', 'scratch', 0)
        w = Writer(sides, 'path', 0)
        w['start'] = rng.randrange(4096)
        w['cost'] = 0
        w['count'] = len(steps) - 1
        w.done()
        sides.set_pointer('path', 0, 'steps', ('region', 'scratch', 0))
        return ('region', 'path', 0)
    if token.startswith('&script:'):
        parts = token.split(':')
        state = script_state(sides, parts[1], rng, 'small' in parts)
        if 'manned' in parts:
            team_state(sides, state[2], rng)
        return state
    if token in POINTERS:
        name, count = POINTERS[token]
        if name in ('unit_pool', 'structure_pool', 'team_pool'):
            return ('region', name, used(sides, name, rng))
        return ('region', name, rng.randrange(count))
    raise ValueError('no pointer argument for ' + token)


class Writer:
    """Fields of one element of a region, on both sides."""

    def __init__(self, sides, region, element):
        self.sides, self.region, self.element = sides, region, element
        self.type = next(r for r in sides.regions if r.name == region).element
        self.data = sides.get(region, element)

    def __setitem__(self, name, value):
        at, kind = self.sides.types.field(self.type, name)
        size = self.sides.types.dos_size(kind)
        self.data[at:at + size] = (value & (1 << 8 * size) - 1).to_bytes(size, 'little')

    def done(self):
        self.sides.put(self.region, self.element, self.data)


BYTE, WORD = ['i', 1, False], ['i', 2, False]
ICON_GROUPS, ICONS_EACH = 16, 80
# What Setup gives the script images: a table of starts and code.
SCRIPTS = ('unit_script', 'build_script', 'team_script')


class Blocks:
    """Blocks of both sides one behind the other."""

    def __init__(self, sides):
        self.sides, self.at, self.host = sides, AT, AT      # host records with pointers are larger
        self.limit = AT + 0xf000

    def add(self, name, element, count):
        types = self.sides.types
        self.sides.add_region(name, element, count, self.at, self.host)
        self.at = (self.at + count * types.dos_size(element) + 15) & ~15
        self.host = (self.host + count * types.host_size(element) + 15) & ~15
        assert self.host <= self.limit, 'the blocks do not fit'


def startup(sides, blocks, rng):
    """What the program allocates and loads at its start: the tables of
    ICON.MAP (made up), facing_table, the running stamps and explosions, the
    script images."""
    blocks.add('stamp_images', WORD, ICON_GROUPS + ICON_GROUPS * ICONS_EACH)
    words = [ICON_GROUPS + ICONS_EACH * g for g in range(ICON_GROUPS)]
    words += [group * 24 + i for group in range(ICON_GROUPS) for i in range(ICONS_EACH)]
    sides.fill('stamp_images', struct.pack('<%dH' % len(words), *words))
    sides.point('stamp_images', 'stamp_images')
    icons = lambda group, i: words[words[group] + i]
    for name, group, i in (('fog_image', 7, 15), ('bloom_image', 10, 0), ('slab_image', 8, 2),
                           ('terrain_image', 9, 0), ('wall_image', 6, 0)):
        sides.set_int(name, icons(group, i))
    blocks.add('facing_table', BYTE, 256)
    sides.fill('facing_table', bytes(((i + 8 & 0xf0) >> 4) << 4 | (i + 16 & 0xe0) >> 5 for i in range(256)))
    sides.point('facing_table', 'facing_table')
    for name, count in (('image_stamp_records', 112 if core.V107 else 110), ('effect_records', 32)):
        element = sides.pointees[sides.variables[name][1]]
        blocks.add(name, element, count)
        sides.point(name, name)
    # the strings of the game (made up): a table of offsets, all of one text
    text = struct.pack('<600H', *[1200] * 600) + b'text\0'
    blocks.add('text_resource', BYTE, len(text))
    sides.fill('text_resource', text)
    sides.point('text_resource', 'text_resource')
    for name in SCRIPTS:
        blocks.add(name + '.order', WORD, 32)
        blocks.add(name + '.data', WORD, 64)
        sides.fill(name + '.order', struct.pack('<32H', *[rng.randrange(60) for _ in range(32)]))
        # instructions: any opcode, parameters and jump targets that stay in the data
        sides.fill(name + '.data', struct.pack('<64H', *[
            rng.choice((0, 0x4000, 0x2000)) | rng.randrange(19) << 8 | rng.randrange(30) if rng.random() < 0.9
            else 0x8000 | rng.randrange(30) for _ in range(64)]))
        sides.point_field(name, 'order', name + '.order')
        sides.point_field(name, 'data', name + '.data')


def populate(sides, rng):
    blocks = Blocks(sides)
    for name, count in POOLS:
        blocks.add(name, sides.pointees[sides.variables[name][1]], count)
        sides.point(name, name)
    startup(sides, blocks, rng)
    extras(sides, blocks, rng)
    for tile in range(4096):
        ground = rng.randrange(200, 340) if rng.random() < 0.8 else rng.randrange(0, 1300)
        overlay = rng.choice((0, 0, rng.randrange(128)))
        flags = rng.choice((0, 0, rng.getrandbits(8)))
        sides.put('map_records', tile,
                  struct.pack('<HBB', ground | overlay << 9, flags, rng.choice((0, rng.randrange(1, 100)))))
    for house in range(6):
        sides.call('house_allocate', [house])
        w = Writer(sides, 'house_pool', house)
        for name, high in (('credits', 5000), ('storage', 3000), ('power_available', 500),
                           ('power_required', 500), ('unit_maximum', 25), ('harvesters', 4),
                           ('windtraps', 5), ('quota', 3000)):
            w[name] = rng.randrange(high)
        w['allies'] = rng.getrandbits(6)
        w['location'] = position(rng)
        w['structures'] = rng.getrandbits(19)
        w.done()
    sides.set_int('player_house', rng.randrange(3))
    sides.point('house_current', 'house_pool', rng.randrange(6))
    sides.point('player_house_record', 'house_pool', struct.unpack('<h', sides.dos_bytes(sides.public['player_house'], 2))[0])
    for _ in range(40):
        kind, owner = rng.randrange(UNIT_TYPES), rng.randrange(6)
        sides.call('unit_allocate', [0, kind, owner])
    for index in range(20):
        sides.call('structure_allocate', [index, rng.randrange(STRUCTURE_TYPES)])
    for index in range(8):
        sides.call('team_allocate', [index])
    for unit in range(102):
        w = Writer(sides, 'unit_pool', unit)
        w['position'] = position(rng)
        w['hitpoints'] = rng.randrange(0, 600)
        w['action'] = rng.randrange(14)
        w['queued'] = rng.choice((-1, rng.randrange(14)))
        w['target_attack'] = reference(rng)
        w['target_move'] = reference(rng)
        w['destination'] = position(rng)
        w['load'] = rng.randrange(101)
        w['speed'] = rng.randrange(256)
        w['phase'] = rng.randrange(256)
        w['fraction'] = rng.randrange(256)
        w['team'] = rng.choice((0, rng.randrange(1, 9)))
        w['link'] = rng.choice((-1, -1, rng.randrange(102)))
        w['deviation'] = rng.choice((0, rng.randrange(120)))
        at = sides.types.field(w.type, 'facing')[0]
        w.data[at:at + 6] = bytes(rng.getrandbits(8) for _ in range(6))
        script = sides.types.field(w.type, 'script')[0]
        variables = sides.types.field(sides.pointees['struct Script'], 'variables')[0]
        struct.pack_into('<5H', w.data, script + variables,
                         *[rng.choice((0, reference(rng))) for _ in range(5)])
        w.done()
    for structure in range(82):
        w = Writer(sides, 'structure_pool', structure)
        w['position'] = position(rng) & 0xff00ff00
        w['owner'] = rng.randrange(6)
        w['hitpoints'] = rng.randrange(0, 2000)
        w['hitpoints_max'] = rng.randrange(100, 2000)
        w['state'] = rng.randrange(-2, 3)
        w['countdown'] = rng.randrange(0, 2000)
        w['upgrade_level'] = rng.randrange(3)
        w.done()


def worlds(sides, count=3):
    """Snapshots of count states."""
    out = []
    sides.reset()
    pristine = sides.save()
    for number in range(count):
        sides.restore(pristine)
        populate(sides, random.Random('world %d' % number))
        out.append(sides.save())
    return out
