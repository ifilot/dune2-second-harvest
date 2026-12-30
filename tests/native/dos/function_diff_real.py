"""Real game states for function_diff.py: the game's own scenario_load run on
both sides, its file calls answered from the game's archives, with the real
ICON.MAP, script programs and string table."""
import ctypes
import struct
from pathlib import Path

import function_diff_core as core
import function_diff_world as world

GAME = Path(__file__).resolve().parents[3] / 'binaries/game-v1.0'
AT = 0xc0000                    # DOS linear; free, above the video memory
ROOM = 0x30000
PAGE = 0x78000                  # behind the overlays (v1.07: to 77863h) and under the stack; a segment from
                                # F000h on would be taken for an XMS handle by memory_copy
ROW64 = 256                     # bytes of tile row 64 on the host
BYTE, WORD = world.BYTE, world.WORD


# the game files of the version compared
GAME = core.ROOT / ('build/dune2/v107-files/game' if core.V107 else 'binaries/game-v1.0')


def archives():
    """name -> bytes of every file of the PAK archives."""
    files = {}
    for path in sorted(GAME.glob('*.PAK')):
        data = path.read_bytes()
        at, entries = 0, []
        while True:
            offset = struct.unpack_from('<I', data, at)[0]
            at += 4
            if not offset:
                break
            end = data.index(0, at)
            entries.append((data[at:end].decode('latin1').upper(), offset))
            at = end + 1
            if at >= entries[0][1]:
                break
        for (name, offset), (_, after) in zip(entries, entries[1:] + [('', len(data))]):
            files[name] = data[offset:after or len(data)]
    return files


def chunks(emc):
    """The chunks of an EMC file."""
    assert emc[:4] == b'FORM'
    at, out = 12, {}
    while at + 8 <= len(emc):
        name, size = emc[at:at + 4], struct.unpack_from('>I', emc, at + 4)[0]
        out[name.decode()] = emc[at + 8:at + 8 + size]
        at += 8 + size + (size & 1)
    return out


class Files:
    """The files the program asks for, on both sides."""

    def __init__(self):
        self.files = archives()
        self.asked = set()

    def find(self, access, name):
        return int(access.string(name).upper() in self.files)

    def read(self, access, name, buffer, size):
        wanted = access.string(name).upper()
        self.asked.add(wanted)
        data = self.files[wanted][:size]
        access.write(buffer, data)
        return len(data)

    # -- a saved game, read by the program's own load_game --------------------

    def chunk_open(self, access, name):
        self.saved = savegame_chunks(self.files[access.string(name).upper()])
        return 5

    def chunk_read(self, access, handle, tag, destination, size):
        data = self.saved.get(struct.pack('<I', tag & 0xffffffff), b'')[:size & 0xffffffff]
        if data:
            access.write(destination, data)
        return len(data)

    def chunk_length(self, access, handle, tag):
        return len(self.saved.get(struct.pack('<I', tag & 0xffffffff), b''))

    def save_stubs(self):
        return [core.Stub('chunk_open', self.chunk_open, raw=True), core.Stub('chunk_read', self.chunk_read, raw=True),
                core.Stub('chunk_close'), core.Stub('message_bar_update'), core.Stub('audio_voice_request')]

    def stubs(self, screen=False):
        out = [core.Stub('file_find', self.find, raw=True),
               core.Stub('resource_read_file', self.read, raw=True),
               # finish_load: voices, not state of the game
               core.Stub('audio_effect_control')]
        # without a screen the pictures are left out as well
        return out if screen else out + [core.Stub('sprite_files_load')]


class Blocks(world.Blocks):
    def __init__(self, sides):
        super().__init__(sides)
        self.at = self.host = AT
        self.limit = AT + ROOM

    def bytes(self, name, data, element=BYTE):
        size = 1 if element == BYTE else 2
        self.add(name, element, (len(data) + size - 1) // size)
        self.sides.fill(name, data + bytes(len(data) % size))


def startup(sides, files):
    """What the program has in memory when a mission begins."""
    blocks = sides.blocks = Blocks(sides)
    # The interrupt vectors as DOSBox sets them, which the original reads for a
    # house without a record: what adaptation D3 puts into its spare record.
    sides.m.uc.mem_write(0, struct.pack('<7HIHHhHhHI', 0x0174, 0x01a2, 0x0008, 0x0070, 0x0008, 0x0070, 0x0008,
                                        0x00080070, 0x0070, 0x1060, -0x1000, 0x1060, -0x1000, 0x1060, 0x0519f000))
    # in the order of initialize_game: map_generate reads one row past the map,
    # which is the unit pool
    counts = dict(world.POOLS)
    if core.V107:
        counts['structure_pool'] = 83        # v1.07: 82 and the one for walls and slabs
    for name in ('map_records', 'unit_pool', 'team_pool', 'house_pool', 'structure_pool'):
        count = counts[name]
        blocks.add(name, sides.pointees[sides.variables[name][1]], count)
        sides.point(name, name)
        if name == 'map_records':
            # R1, R2: tile row 64 has 256 bytes of its own on the host; in
            # DOS it is the first two units, and row64_sync carries it over
            blocks.host += ROW64
    # the page buffer map_generate uses, at the same address on both sides
    sides.add_region('page_back', BYTE, 0x10000, PAGE)
    sides.set_int('page_sizes', 0xfa00, 4, offset=12)       # SLOT_BACK, where load_game reads
    sides.set_int('page_segments', PAGE >> 4, offset=6)
    sides.set_int('page_segments', PAGE >> 4, offset=4)
    # ICON.MAP and what initialize_icons takes from it
    icons = files.files['ICON.MAP']
    blocks.bytes('stamp_images', icons, WORD)
    sides.point('stamp_images', 'stamp_images')
    words = struct.unpack('<%dH' % (len(icons) // 2), icons[:len(icons) & ~1])
    for name, group, i in (('fog_image', 7, 15), ('bloom_image', 10, 0), ('slab_image', 8, 2),
                           ('terrain_image', 9, 0), ('wall_image', 6, 0)):
        sides.set_int(name, words[words[group] + i])
    sides.set_int('initialize_icons_loaded', 1)
    for name in ('remap_house', 'remap_dark', 'remap_light'):
        blocks.add(name, BYTE, 256)
        sides.point(name, name)
    blocks.add('facing_table', BYTE, 256)
    sides.fill('facing_table', bytes(((i + 8 & 0xf0) >> 4) << 4 | (i + 16 & 0xe0) >> 5 for i in range(256)))
    sides.point('facing_table', 'facing_table')
    for name, count in (('image_stamp_records', 112 if core.V107 else 110), ('effect_records', 32)):
        blocks.add(name, sides.pointees[sides.variables[name][1]], count)
        sides.point(name, name)
    # the script programs, as script_resource_load leaves them
    for name, file, callbacks in (('unit_script', 'UNIT.EMC', 'unit_callbacks'),
                                  ('build_script', 'BUILD.EMC', 'structure_callbacks'),
                                  ('team_script', 'TEAM.EMC', 'team_callbacks')):
        parts = chunks(files.files[file])
        order = parts['ORDR']
        order = b''.join(order[i:i + 2][::-1] for i in range(0, len(order), 2))
        for field, data, element in (('order', order, WORD), ('data', parts['DATA'], WORD),
                                     ('text', parts.get('TEXT', b''), BYTE)):
            if data:
                blocks.bytes('%s.%s' % (name, field), data, element)
                sides.point_field(name, field, '%s.%s' % (name, field))
        # owns_storage: each part here is a block at offset 0 of its segment,
        # which the port's load_pc and save_pc take for a program that owns its
        # memory (scriptpos.h); in the game unit_script does not
        for field, value in (('order_word_count', len(order) // 2), ('data_word_count', len(parts['DATA']) // 2),
                             ('owns_storage', 1)):
            at = sides.types.field(sides.variables[name], field)[0]
            host = next(a for f, a, _, _ in sides.types.records[sides.variables[name][1]][2] if f == field)
            sides.m.uc.mem_write(sides.public[name] + at, struct.pack('<H', value))
            ctypes.memmove(sides.base + sides.symbols[name][0] + host, struct.pack('<H', value), 2)
        at = sides.types.field(sides.variables[name], 'callbacks')[0]
        host = next(a for f, a, _, _ in sides.types.records[sides.variables[name][1]][2] if f == 'callbacks')
        far, address = sides.place(('sym', callbacks))
        sides.m.uc.mem_write(sides.public[name] + at, struct.pack('<HH', *far))
        ctypes.memmove(sides.base + sides.symbols[name][0] + host, struct.pack('<Q', address), 8)
    blocks.bytes('text_resource', files.files['DUNE.ENG'])
    sides.point('text_resource', 'text_resource')
    world.extras(sides, blocks, None)
    blocks.bytes('audio_voice_buffer', bytes(0x3000))
    sides.point('audio_voice_buffer', 'audio_voice_buffer')
    sides.set_int('audio_voice_capacity', 0x3000, sides.types.dos_size(sides.variables['audio_voice_capacity']))


def load(sides, files, mission, owner, finish=False, screen=False):
    """A mission as scenario_load leaves it, or with finish as mission_start
    does (finish_load behind it). Returns what differs between the two sides
    after the calls."""
    startup(sides, files)
    if screen:
        import function_diff_screen
        function_diff_screen.pages(sides)
    sides.calls = [[], []]
    sides.mark()
    dos, host = sides.call('scenario_load', [mission, owner], limit=3_000_000_000)
    if finish:
        sides.call('finish_load', [], limit=3_000_000_000)
    differences, _ = sides.differences(everything=True)
    if dos != host or dos != 1:
        differences.insert(0, ('result', dos, host))
    return differences


def savegame_chunks(data):
    """The chunks of a saved game: tag -> payload."""
    if data[:4] != b'FORM':
        raise ValueError('not an IFF FORM')
    at, found = 12, {}
    while at + 8 <= len(data):
        if data[at:at + 4] == bytes(4):
            at += 4
            continue
        length = struct.unpack_from('>I', data, at + 4)[0]
        found[data[at:at + 4]] = data[at + 8:at + 8 + length]
        at += 8 + length + (length & 1)
    return found


def load_save(sides, files, path, screen=False):
    """A saved game as load_game leaves it, on both sides; the stubs of
    files.save_stubs() must be planted. screen: with pages and fonts, for a
    player's palace that loads its weapon: the passes draw the panel then.
    Returns what differs."""
    startup(sides, files)
    if screen:
        import function_diff_screen
        function_diff_screen.pages(sides)
    files.files['_SAVE000.DAT'] = Path(path).read_bytes()
    sides.fill('string0', b'_SAVE000.DAT'.ljust(64, b'\0'))
    sides.calls = [[], []]
    sides.mark()
    sides.call('load_game', [('region', 'string0', 0)], limit=3_000_000_000)
    differences, _ = sides.differences(everything=True)
    if sides.calls[0] != sides.calls[1]:
        differences.insert(0, ('calls', sides.calls[0][:6], sides.calls[1][:6]))
    if screen:
        function_diff_screen.setup(sides, files, sides.blocks)
    return differences


# (owner 0 H, 1 A, 2 O; mission): the start of each house and three later ones
STATES = ((0, 1), (1, 1), (2, 1), (1, 6), (0, 12), (2, 21))


def worlds(sides, states=STATES, screen=False):
    """Snapshots of missions as they begin; screen: with pages, fonts and
    sprites (function_diff_screen)."""
    files = Files()
    sides.reset()
    pristine = sides.save()
    sides.plant(files.stubs(screen))
    out = []
    for owner, mission in states:
        sides.restore(pristine)
        sides.set_int('clock_game_ticks', 1000, 4)
        sides.set_int('clock_ui_ticks', 1000, 4)
        differences = load(sides, files, mission, owner, finish=True, screen=screen)
        differences = [x for x in differences if not x[0].startswith(('_OvrDosHandle', 'driver_'))]
        if differences:
            raise RuntimeError('mission %d of house %d does not load alike: %r' % (mission, owner, differences[:3]))
        # what the update passes leave set
        sides.point('house_current', 'house_pool', owner)
        out.append(sides.save())
    if screen:
        # behind every scenario_load: what setup stubs would disturb it
        import function_diff_screen
        at, host = sides.blocks.at, sides.blocks.host
        for i, (owner, mission) in enumerate(states):
            sides.restore(out[i])
            sides.set_int('player_house', owner)
            # the same addresses in every world: the DOS drivers keep pointers
            # in the code segment, which is one for all of them
            sides.blocks.at, sides.blocks.host = at, host
            function_diff_screen.setup(sides, files, sides.blocks)
            out[i] = sides.save()
        # and from here on the code segment is state too: a case that binds
        # another font must not leave it to the next
        sides.code_spans.append((0x10000, sides.code_end - 0x10000))
        for i in range(len(out)):
            sides.restore(out[i])
            out[i] = sides.save()
    return out
