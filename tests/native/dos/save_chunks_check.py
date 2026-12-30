#!/usr/bin/env python3
"""All chunks of saved games through the port's and the original's routines.

The port's side is the whole program as a shared object: the translator's
savegame.c, loadgame.c and pool files with replace/game/savegame.c and
loadgame.c. The original's side is the overlays under the emulator. Both get
their pools, map and program scripts at the same places of memory, the same
generated map (random; initialize_icons and map_generate are stood aside) and
the same chunks, in load_game's order INFO, MAP, PLYR, UNIT, BLDG, TEAM, and
then save in save_game's order. Compared after loading: the map, the four
pools, the globals the loaders write; after saving: the six chunks, byte for
byte, pointers in records as the places they point to.

Inputs: the saves of tests/native/fixtures, then random chunks (which give
the TEAM records). More saved games of v1.0 can be named.

  PORT_LOWER=<translator> python3 tests/native/dos/save_chunks_check.py [save ...]
"""
import ctypes as C
import random
import re
import shutil
import struct
import sys
from pathlib import Path

sys.dont_write_bytecode = True
from save_translation import (ROOT, V107, WORK, DEFINES, run, shared_program,  # noqa: E402
                              translate)
import dune2_port_emu_overlay  # noqa: E402
from savegame_check import chunks  # noqa: E402

HARNESS = r'''#include <stdint.h>
uint32_t harness_seed;
void __wrap_initialize_icons(void) {}
void __wrap_map_generate(int32_t seed) { harness_seed = (uint32_t)seed; }
void __wrap_host_service(void) {}
void __wrap_sprite_files_load(void) {}
void __wrap_audio_effect_control(void) {}
void __wrap_remap_house_fill(void) {}
void __wrap_image_stamp_start(void) {}
'''
# what finish_load calls that needs the game's files, a device or a pool that
# this check does not set up
NO_EFFECT = ('sprite_files_load', 'audio_effect_control', 'remap_house_fill',
             'image_stamp_start')
WRAPS = ('initialize_icons', 'map_generate', 'host_service') + NO_EFFECT

# The image table that the loaded map's fog is drawn from: a made-up one, the
# same on both sides, with images that fit Tile.overlay. ICON_GROUP_FOG is 7.
IMAGES = [(i * 7) % 127 + 1 for i in range(2048)]
FOG_IMAGE = IMAGES[IMAGES[7] + 15]
# what finish_load leaves behind for the painter
MARKS = ('tile_dirty', 'tile_repaint', 'tile_updates', 'map_ground_updates', 'fog_image')

# segments of what the routines work on, the same on both sides
STAMPS = 0x4e00
MAP, UNITS, TEAMS, HOUSES, STRUCTURES = 0x5000, 0x5400, 0x5900, 0x5a00, 0x5b00
# The unit pool follows the map in DOS: tile row 64 is units 0 and 1. Here the
# port's row has 256 bytes of its own and the pool stands behind them; in the
# program the map and the row stand outside the slot (dos_map_room).
HOST_UNITS = UNITS + 16
SCRIPTS = {'unit_script': 0x5d00, 'build_script': 0x5e00, 'team_script': 0x5f00}
# The data block's offset. Not 0: a stopped script is saved as a value made of
# the whole segment:offset, whose low word hides the sign at offset 0.
DATA_AT = 6
ORDER_AT = 0x100
# tag: pool segment, DOS and host record size, offset of the Script, records
POOLS = {b'UNIT': (UNITS, 128, 136, 0x12, 102), b'BLDG': (STRUCTURES, 88, 96, 0x12, 82),
         b'TEAM': (TEAMS, 83, 91, 0x1e, 16), b'PLYR': (HOUSES, 66, 66, None, 6)}
LOADS = ((b'INFO', '_load_info'), (b'MAP ', '_load_map'), (b'PLYR', '_load_houses'),
         (b'UNIT', '_load_units'), (b'BLDG', '_load_structures'), (b'TEAM', '_load_teams'))
SAVES = ((b'INFO', '_save_info'), (b'PLYR', '_save_houses'), (b'UNIT', '_save_units'),
         (b'BLDG', '_save_structures'), (b'MAP ', '_save_map'), (b'TEAM', '_save_teams'))
# globals the loaders write and the writers read; pointers: into which pool
PLAIN = ('campaign_level', 'clock_game_ticks', 'credit_start_limit', 'ground_images',
         'hints_shown', 'missile_countdown', 'order_action', 'placement_type', 'player_house',
         'region_chosen', 'scenario', 'scenario_number', 'scenario_start_ticks',
         'selected_tile', 'selection_saved_tile', 'selection_shown_tile', 'starport_stock',
         'ui_mode', 'ui_mode_wanted', 'view_origin', 'view_wanted')
if V107:
    PLAIN += ('placement_index', 'starport_index')
POINTERS = {'missile_unit': b'UNIT', 'order_unit': b'UNIT', 'selected_unit': b'UNIT',
            'placement_structure': b'BLDG', 'player_house_record': b'PLYR'}


class Differs(Exception):
    pass


def same(what, dos, host):
    if dos != host:
        if isinstance(dos, bytes) and len(dos) == len(host):
            at = next(i for i in range(len(dos)) if dos[i] != host[i])
            what += ' byte %d' % at
            dos, host = dos[at:at + 8].hex(), host[at:at + 8].hex()
        raise Differs('%s: DOS %r, host %r' % (what, dos, host))


# saved games that DOS wrote; v1.07 refuses those of v1.0
FIXTURES = ROOT / 'tests/native/fixtures' / ('v107' if V107 else '')


def original():
    """The emulator with the original of the version under test."""
    if not V107:
        return dune2_port_emu_overlay.OverlayMachine()
    import dune2_port_emu_v107 as v107
    import dune2_reference
    v107.VERSION.read()
    saved = dune2_reference.reference_file, dune2_reference.ORIGINAL
    dune2_reference.reference_file = lambda given: given
    dune2_reference.ORIGINAL = v107.VERSION.pin
    try:
        return dune2_port_emu_overlay.OverlayMachine(v107.VERSION.reference_path(), v107.MAP)
    finally:
        dune2_reference.reference_file, dune2_reference.ORIGINAL = saved


class Pair:
    count = 0

    def __init__(self, library, sizes, rng):
        m = self.m = original()
        Pair.count += 1
        copy = library.with_name('%s.%d' % (library.name, Pair.count))
        shutil.copy(library, copy)
        lib = self.lib = C.CDLL(str(copy))
        copy.unlink()
        self.sizes = sizes
        self.rng = rng
        self.base = C.addressof((C.c_uint8 * 0x110000).in_dll(lib, 'dos_memory'))
        self.seeds = []
        self.stub('_initialize_icons', lambda: None)
        self.stub('_map_generate', self.generate)
        for routine, segment in (('unit_pool_initialize', UNITS),
                                 ('structure_pool_initialize', STRUCTURES),
                                 ('team_pool_initialize', TEAMS),
                                 ('house_pool_initialize', HOUSES)):
            m.call('_' + routine, 0, segment)
            function = getattr(lib, routine)
            function.argtypes, function.restype = [C.c_void_p], C.c_uint32
            function(self.base + (HOST_UNITS if segment == UNITS else segment) * 16)
        for name, segment in SCRIPTS.items():
            seg, off = m.symbol('_' + name)
            m.write(seg, off + 4, struct.pack('<HH', DATA_AT, segment))
            self.variable(name).value = None
            C.c_void_p.from_buffer((C.c_uint8 * 16).in_dll(lib, name), 8).value = (
                self.base + segment * 16 + DATA_AT)
        if V107:
            # its finish_load starts the script of every structure again: an
            # order table for each program. The programs own their memory
            # here, so that the data's offset is DATA_AT on both sides.
            for name, segment in SCRIPTS.items():
                seg, off = m.symbol('_' + name)
                self.fill(segment * 16 + ORDER_AT, struct.pack('<64H', *range(1, 65)))
                m.write(seg, off + 8, struct.pack('<HH', ORDER_AT, segment))
                m.write(seg, off + 20, struct.pack('<H', 1))
                host = (C.c_uint8 * 38).in_dll(lib, name)
                C.c_void_p.from_buffer(host, 16).value = self.base + segment * 16 + ORDER_AT
                C.c_uint16.from_buffer(host, 36).value = 1
        # the generated map, the same on both sides
        tiles = rng.randbytes(4096 * 4)
        self.fill(MAP * 16, tiles)
        m.write(*m.symbol('_map_records'), struct.pack('<HH', 0, MAP))
        C.c_void_p.in_dll(lib, 'map_records').value = self.base + MAP * 16
        self.set('ground_images', rng.randbytes(sizes['ground_images']))
        self.set('fog_image', struct.pack('<H', FOG_IMAGE))
        self.fill(STAMPS * 16, struct.pack('<2048H', *IMAGES))
        m.write(*m.symbol('_stamp_images'), struct.pack('<HH', 0, STAMPS))
        self.variable('stamp_images').value = self.base + STAMPS * 16
        for name in MARKS[:-1]:
            self.set(name, bytes(sizes[name]))
        for name in NO_EFFECT:
            self.stub('_' + name, lambda: None)
        self.set('clock_game_ticks', struct.pack('<I', rng.getrandbits(31)))
        self.set('checks_suspended', struct.pack('<H', 1))     # as in save_game

    def stub(self, symbol, action):
        from unicorn import UC_HOOK_CODE
        seg, off = self.m.symbol(symbol)
        self.m.write(seg, off, b'\xcb')
        self.m.uc.hook_add(UC_HOOK_CODE, lambda *_: action(), None, seg * 16 + off, seg * 16 + off)

    def generate(self):
        self.seeds.append(struct.unpack('<I', self.m.read(self.m.reg('ss'), self.m.reg('sp') + 4, 4))[0])

    def variable(self, name):
        return C.c_void_p.in_dll(self.lib, name)

    def fill(self, linear, data):
        self.m.write(linear >> 4, linear & 15, data)
        C.memmove(self.base + linear, data, len(data))

    def set(self, name, data):
        self.m.write(*self.m.symbol('_' + name), data)
        C.memmove((C.c_uint8 * len(data)).in_dll(self.lib, name), data, len(data))

    def records(self, tag, dos):
        """A pool as (bytes without pointers, where each points) records."""
        segment, dos_size, host_size, at, count = POOLS[tag]
        size = dos_size if dos else host_size
        if not dos and segment == UNITS:
            segment = HOST_UNITS
        data = (self.m.read(segment, 0, size * count) if dos
                else C.string_at(self.base + segment * 16, size * count))
        out = []
        for i in range(count):
            record = data[i * size:(i + 1) * size]
            if at is None:
                out.append((record, 0, 0))
            elif dos:
                off, seg, image_off, image_seg = struct.unpack_from('<4H', record, at)
                out.append((record[:at] + record[at + 8:], seg * 16 + off, image_seg * 16 + image_off))
            else:
                instruction, image = struct.unpack_from('<QQ', record, at)
                if image:       # the script structures lie elsewhere on each side
                    for name in SCRIPTS:    # else a damaged pointer: as it is
                        if image == C.addressof((C.c_uint8 * 1).in_dll(self.lib, name)):
                            seg, off = self.m.symbol('_' + name)
                            image = seg * 16 + off
                out.append((record[:at] + record[at + 16:],
                            instruction - self.base if instruction else 0, image))
        return out

    def pointer(self, name, dos):
        tag = POINTERS[name]
        segment, dos_size, host_size = POOLS[tag][:3]
        if dos:
            off, seg = struct.unpack('<HH', self.m.read(*self.m.symbol('_' + name), 4))
            linear, size = seg * 16 + off, dos_size
        else:
            value = self.variable(name).value
            linear, size = (value - self.base if value else 0), host_size
        if not linear:
            return None
        if not dos and segment == UNITS:
            segment = HOST_UNITS
        index, rest = divmod(linear - segment * 16, size)
        assert not rest, (name, dos, linear)
        return index

    def finish(self):
        """mission.c's finish_load on both sides, which load_game calls after
        the chunks."""
        self.m.call('_finish_load', limit=400_000_000)
        self.lib.finish_load()
        self.compare_state('finished')
        for name in MARKS:
            size = self.sizes[name]
            same('finished ' + name, self.m.read(*self.m.symbol('_' + name), size),
                 C.string_at(C.addressof((C.c_uint8 * size).in_dll(self.lib, name)), size))

    def sync_row64(self):
        function = self.lib.row64_sync
        function.argtypes = [C.c_void_p] * 3
        pool = self.base + HOST_UNITS * 16
        function(self.base + MAP * 16, pool, pool + POOLS[b'UNIT'][2])

    def row64(self, rng):
        """Writes to the tiles behind the map, as a Death Hand makes them, then
        row64_sync: the unit records and the row agree with DOS, but for the
        eight bytes of each record that are pointers."""
        spare = self.base + MAP * 16 + 16384
        written = set()

        def agree(what):
            dos = bytearray(self.m.read(MAP, 16384, 256))
            host = bytearray(C.string_at(spare, 256))
            # the segment of DGROUP, where DOS was loaded and where the port
            # takes it to be
            for at in (24, 25, 152, 153):
                if at not in written and dos[at & ~1:(at & ~1) + 2] != b'\0\0':
                    dos[at] = host[at]
            same(what + ' row 64', bytes(dos), bytes(host))
            for i, pair in enumerate(zip(self.records(b'UNIT', True), self.records(b'UNIT', False))):
                if any(128 * i + at in written for at in range(22, 26)):
                    pair = [record[:2] for record in pair]
                same('%s unit %d' % (what, i), *pair)
        self.sync_row64()
        agree('before writes')
        images = {d: self.m.read(MAP, 16384 + d, 1) for d in range(256) if 22 <= d % 128 < 26}
        rows = {d: C.string_at(spare + d, 1) for d in images}
        # instruction offsets as effects and spice write them, then anything
        for offsets in ((18, 146), rng.sample(range(256), 40)):
            for d in offsets:
                old = self.m.read(MAP, 16384 + d, 1)[0]
                value = bytes([old ^ 0x80 if len(offsets) == 2 else rng.randrange(256)])
                if d % 128 in (20, 21):
                    continue    # a segment that the host pointer cannot keep apart
                written.add(d)
                self.m.write(MAP, 16384 + d, value)
                C.memmove(spare + d, value, 1)
            self.sync_row64()
            agree('after writes')
        # the image pointers back, which save_pc goes through
        for d, value in images.items():
            written.discard(d)
            self.m.write(MAP, 16384 + d, value)
            C.memmove(spare + d, rows[d], 1)
        self.sync_row64()
        agree('after the image pointers are back')

    def stop_scripts(self):
        """Null instructions, as stopped scripts have them: every third loaded
        record on both sides. Loading alone never leaves one."""
        for tag in (b'UNIT', b'BLDG', b'TEAM'):
            segment, dos_size, host_size, at, count = POOLS[tag]
            loaded = [i for i, record in enumerate(self.records(tag, True)) if record[1]]
            for i in loaded[::3]:
                self.m.write(segment, i * dos_size + at, bytes(4))
                start = HOST_UNITS if segment == UNITS else segment
                C.memset(self.base + start * 16 + i * host_size + at, 0, 8)

    def compare_state(self, what):
        same(what + ' map', self.m.read(MAP, 0, 4096 * 4), C.string_at(self.base + MAP * 16, 4096 * 4))
        for tag in POOLS:
            for i, (dos, host) in enumerate(zip(self.records(tag, True), self.records(tag, False))):
                same('%s %s %d' % (what, tag.decode(), i), dos, host)
        for name in PLAIN:
            size = self.sizes[name]
            same('%s %s' % (what, name), self.m.read(*self.m.symbol('_' + name), size),
                 C.string_at(C.addressof((C.c_uint8 * size).in_dll(self.lib, name)), size))
        for name in POINTERS:
            same('%s %s' % (what, name), self.pointer(name, True), self.pointer(name, False))

    def load(self, found):
        m = self.m
        for tag, routine in LOADS:
            data = found.get(tag)
            if data is None:        # chunk_write leaves an empty chunk out
                data = b''
            m.next_scratch = 0x9100
            scratch = m.alloc(len(data) // 16 + 1)
            m.write(scratch, 0, data)
            m.call(routine, 0, scratch, len(data), limit=200_000_000)
            function = getattr(self.lib, routine[1:])
            function.argtypes = [C.c_void_p, C.c_uint16]
            function(C.create_string_buffer(data, len(data) + 16), len(data))
        same('seed', self.seeds[-1], C.c_uint32.in_dll(self.lib, 'harness_seed').value)

    def save(self):
        out = {}
        for tag, routine in SAVES:
            self.m.next_scratch = 0x9100
            target = self.m.alloc(0x700, 0x55)
            used = self.m.call(routine, 0, target, limit=200_000_000)[0]
            buffer = C.create_string_buffer(b'\x55' * 0x7000, 0x7000)
            function = getattr(self.lib, routine[1:])
            function.argtypes, function.restype = [C.c_void_p], C.c_uint16
            same(tag.decode() + ' length', used, function(buffer))
            out[tag] = self.m.read(target, 0, used)
            same(tag.decode() + ' saved', out[tag] + b'\x55' * 16, buffer.raw[:used + 16])
        self.m.next_scratch = 0x9100
        return out


def round_trip(pair, found, stopped=False):
    pair.load(found)
    pair.compare_state('loaded')
    if stopped:
        pair.row64(pair.rng)
    if stopped:
        pair.stop_scripts()
    out = pair.save()
    pair.compare_state('saved')
    return out


def check_finish(library, sizes, path):
    pair = Pair(library, sizes, random.Random(path.name))
    # as a generated map: no unit, structure or effect on any tile
    tiles = bytearray(pair.m.read(MAP, 0, 16384))
    for at in range(0, 16384, 4):
        tiles[at + 2] &= 0x0f
        tiles[at + 3] = 0
    pair.fill(MAP * 16, bytes(tiles))
    pair.load(chunks(path.read_bytes()))
    pair.finish()
    pair.save()


def random_chunks(rng):
    units = rng.sample(range(102), rng.randrange(1, 30))
    buildings = rng.sample(range(79), rng.randrange(1, 30))
    teams = rng.sample(range(16), rng.randrange(1, 10))
    houses = rng.sample(range(6), rng.randrange(1, 7))

    def one_of(items):
        return rng.choice([-1, *items])

    def script():
        word = rng.choice([0, rng.randrange(2000), 0x8000, rng.getrandbits(16)])
        return struct.pack('<HHI', word, rng.getrandbits(16), rng.getrandbits(32)) + rng.randbytes(45)

    # campaign_level is 0..9 as in a game: structure_can_upgrade reads past
    # upgrade_campaign for level 3, and adaptation U12 holds only there.
    # A structure in hand always comes with its number (else save_info reads
    # the index through a null pointer).
    # v1.07's load_info keeps the structure in hand as a number; finish_load
    # makes the pointer that save_info reads, so random chunks have none.
    placement = -1 if V107 else rng.randrange(-1, 19)
    placed = one_of(buildings) if placement == -1 else rng.choice(buildings)
    info = bytearray(rng.randbytes(330 if V107 else 328))
    struct.pack_into('<H', info, 0, 599)
    at = 230
    for value, kind in ((rng.getrandbits(16), 'H'), (rng.getrandbits(16), 'H'),
                        (rng.getrandbits(16), 'H'), (rng.randrange(-1, 7), 'b'),
                        (placement, 'b'), (rng.getrandbits(16), 'H'),
                        (placed, 'h'), (one_of(units), 'h'), (one_of(units), 'h'),
                        (rng.getrandbits(16), 'H'), (rng.getrandbits(32), 'I'),
                        (rng.getrandbits(16), 'H'), (rng.randrange(10), 'H'),
                        (rng.getrandbits(32), 'I'), (rng.getrandbits(32), 'I'),
                        (rng.getrandbits(31), 'I'), (rng.getrandbits(16), 'H')):
        struct.pack_into('<' + kind, info, at, value)
        at += struct.calcsize(kind)
    struct.pack_into('<h', info, 326, one_of(units))
    if V107:                        # starport_index
        struct.pack_into('<h', info, 328, one_of(buildings))

    def record(size, head, script_at):
        data = bytearray(rng.randbytes(size))
        data[:len(head)] = head
        data[script_at:script_at + 53] = script()
        return data

    out = {b'INFO': bytes(info)}
    out[b'PLYR'] = b''.join(struct.pack('<H', h) + rng.randbytes(2)
                            + struct.pack('<H', rng.getrandbits(16) | 1) + rng.randbytes(60)
                            for h in houses)
    unit_data = []
    for i in units:
        data = record(128, struct.pack('<HbbHHB', i, rng.randrange(27), -1, rng.getrandbits(16) | 1,
                                       rng.getrandbits(16), rng.choice(houses)), 0x12)
        unit_data.append(data)
    out[b'UNIT'] = b''.join(unit_data)
    structure_data = []
    for i in buildings:
        data = record(88, struct.pack('<HbbHHB', i, rng.randrange(19), -1, rng.getrandbits(16) | 1,
                                      rng.getrandbits(16), rng.choice(houses)), 0x12)
        data[0x4e] = rng.randrange(4)
        data[0x4f] = rng.choice([0, 0, 1, 100])
        structure_data.append(data)
    out[b'BLDG'] = b''.join(structure_data)
    out[b'TEAM'] = b''.join(record(83, struct.pack('<HHHHHHHHH', i, 1, 0, 0, 0, 0, 0, 0,
                                                   rng.choice(houses)), 0x1e) for i in teams)
    out[b'MAP '] = b''.join(struct.pack('<H', i) + rng.randbytes(4)
                            for i in sorted(rng.sample(range(4096), rng.randrange(1, 600))))
    return out


def symbol_sizes(library):
    sizes = {}
    for line in run('nm', '-S', library).split('\n'):
        parts = line.split()
        if len(parts) == 4:
            sizes[parts[3]] = int(parts[1], 16)
    return sizes


def check_random(library, sizes, runs):
    rng = random.Random(11)
    totals = dict.fromkeys([b'UNIT', b'BLDG', b'TEAM', b'PLYR', b'MAP '], 0)
    for number in range(runs):
        pair = Pair(library, sizes, rng)
        found = random_chunks(rng)
        try:
            out = round_trip(pair, found, stopped=True)
        except Differs as error:
            raise Differs('run %d: %s' % (number, error))
        for tag, size in ((b'UNIT', 128), (b'BLDG', 88), (b'TEAM', 83), (b'PLYR', 66), (b'MAP ', 6)):
            totals[tag] += len(out[tag]) // size
    return ', '.join('%s %d' % (t.decode().strip(), n) for t, n in totals.items())


class Image(C.Structure):
    """struct ScriptImage on the host."""
    _pack_ = 1
    _layout_ = 'ms'
    _fields_ = [('text', C.c_void_p), ('data', C.c_void_p), ('order', C.c_void_p),
                ('order_word_count', C.c_uint16), ('data_word_count', C.c_uint16),
                ('callbacks', C.c_void_p), ('owns_storage', C.c_uint16)]


class Script(C.Structure):
    _fields_ = [('instruction', C.c_void_p), ('image', C.c_void_p), ('rest', C.c_uint8 * 64)]


def check_script_pointers(library, sizes, runs):
    """save_pc and load_pc for program scripts laid out as DOS lays them out:
    unit_script in storage 256 bytes after the normalized facing_table (text,
    order, data; the pointer not normalized), the others in blocks of their
    own. The DOS values are those of the original's two routines. Returns the
    number of stopped, running and loaded scripts."""
    rng = random.Random(23)
    pair = Pair(library, sizes, rng)
    m, lib, base = pair.m, pair.lib, pair.base
    lib.save_pc.argtypes = [C.c_void_p]
    lib.load_pc.argtypes = [C.c_void_p, C.c_void_p]
    assert sizes['unit_script'] == C.sizeof(Image), sizes['unit_script']
    image = Image.in_dll(lib, 'unit_script')
    at_seg, at_off = m.symbol('_unit_script')
    done = [0, 0, 0]
    for number in range(runs):
        segment = rng.randrange(0x5c00, 0x6800)
        own = number % 4 == 3
        if own:
            text = order = data = 0
        else:
            text = rng.randrange(16) + 0x100
            order = text + 2 * rng.choice((0, 0, rng.randrange(1, 40)))
            data = order + 2 * rng.randrange(1, 60)
            text = text if order != text else 0
        image.text = base + segment * 16 + text if text else None
        image.order = None if own else base + segment * 16 + order
        image.data = base + segment * 16 + data
        image.owns_storage = own
        m.write(at_seg, at_off, struct.pack('<6H', text, segment if text else 0, data, segment,
                                            order, segment if order else 0))
        m.write(at_seg, at_off + 20, struct.pack('<H', own))
        saved = []
        for words in (None, 0, rng.randrange(1, 2000)):     # stopped, running
            m.next_scratch = 0x9100
            record = m.alloc(4)
            pointer = 0 if words is None else segment << 16 | data + 2 * words
            m.write(record, 0, struct.pack('<I2H16x', pointer, at_off, at_seg))
            m.call('_save_pc', 0, record)
            dos = struct.unpack('<I', m.read(record, 0, 4))[0]
            host = Script(None if words is None else image.data + 2 * words, C.addressof(image))
            lib.save_pc(C.byref(host))
            what = 'script %d (data %04X:%04X): save_pc of %s' % (
                number, segment, data, 'a stopped one' if words is None else 'word %d' % words)
            same(what, '%08X' % dos, '%08X' % ((host.instruction or 0) & 0xffffffff))
            done[words is not None] += 1
            saved.append(dos)
        for value in saved + [rng.getrandbits(32) for _ in range(3)]:
            m.next_scratch = 0x9100
            record = m.alloc(4)
            m.write(record, 0, struct.pack('<I20x', value))
            m.call('_load_pc', 0, record, at_off, at_seg)
            offset, found = struct.unpack('<HH', m.read(record, 0, 4))
            host = Script(value, None)
            lib.load_pc(C.byref(host), C.byref(image))
            same('script %d: load_pc of %08X' % (number, value), found * 16 + offset,
                 (host.instruction or base) - base)
            done[2] += 1
    return done


def main():
    tree = translate()
    saves = [Path(p) for p in sys.argv[1:]] or sorted(FIXTURES.glob('*.dat'))
    library = shared_program(tree, 'chunks', HARNESS, WRAPS)
    sizes = symbol_sizes(library)
    failed = False
    for path in saves:
        pair = Pair(library, sizes, random.Random(path.name))
        found = chunks(path.read_bytes())
        try:
            out = round_trip(pair, found)
            print('%s: %s; identical' % (path.name, ', '.join(
                '%s %d bytes' % (t.decode().strip(), len(out[t])) for t, _ in SAVES)))
        except Differs as error:
            failed = True
            print('%s: FAILED: %s' % (path.name, error))
    try:
        print('random: 40 runs, records %s; identical' % check_random(library, sizes, 40))
    except Differs as error:
        failed = True
        print('random: FAILED: %s' % error)
    try:
        print('script pointers: %d stopped, %d running, %d loaded; identical'
              % tuple(check_script_pointers(library, sizes, 200)))
    except Differs as error:
        failed = True
        print('script pointers: FAILED: %s' % error)
    # v1.07 writes 0 for a stopped script, whatever the offset is
    for name in ('loadgame',) if V107 else ('savegame', 'loadgame'):
        try:
            check_script_pointers(broken_program(tree, '-DSCRIPTPOS_BREAK', name), sizes, 20)
            failed = True
            print('rejection: -DSCRIPTPOS_BREAK in %s NOT rejected' % name)
        except Differs:
            print('rejection: -DSCRIPTPOS_BREAK in %s rejected' % name)
    for path in saves:
        try:
            check_finish(library, sizes, path)
            print('%s: after finish_load: identical' % path.name)
        except Differs as error:
            failed = True
            print('%s: after finish_load: FAILED: %s' % (path.name, error))
    # without adaptation S1 the area walk reads other host objects
    map_c = tree / 'build/port/v100/game/map.c'
    good = map_c.read_text(encoding='latin-1')
    bad, count = re.subn(r'sample = .*area_offsets\[size\];',
                         'sample = ((int32_t (*)[8])unit_wobble_offsets)[size + 1];', good)
    assert count == 1, 'rejection: S1 not found in the translation'
    map_c.write_text(bad, encoding='latin-1')
    broken = shared_program(tree, 'without_s1', HARNESS, WRAPS)
    map_c.write_text(good, encoding='latin-1')
    try:
        check_finish(broken, sizes, saves[0])
        failed = True
        print('rejection: without S1 NOT rejected')
    except Differs as error:
        print('rejection: without adaptation S1 finish_load differs (%s)' % str(error).split(':')[0])
    for switch in ('-DSAVEGAME_BREAK', '-DLOADGAME_BREAK', '-DROW64_BREAK',
                   '-DROW64_POINTER_BREAK'):
        broken = broken_program(tree, switch)
        try:
            check_random(broken, sizes, 10)
            failed = True
            print('rejection: %s NOT rejected' % switch)
        except Differs:
            print('rejection: %s rejected' % switch)
    return 1 if failed else 0


def broken_program(tree, switch, name=None):
    """The program with one replacement built with its test switch."""
    name = name or {'-DSAVEGAME_BREAK': 'savegame', '-DLOADGAME_BREAK': 'loadgame',
            '-DROW64_BREAK': 'gameinit',
            '-DROW64_POINTER_BREAK': 'gameinit'}[switch]
    source = (ROOT / 'src/native/dos/replace/game' / (name + '.c')).read_text()
    harness = HARNESS
    text = '#define %s\n' % switch[2:] + source.replace(
        '../../', str(ROOT / 'src/native/dos') + '/')
    obj = WORK / 'pic' / (name + '_broken.o')
    (WORK / 'pic' / (name + '_broken.c')).write_text(text)
    run('gcc', '-std=c17', '-fsigned-char', '-fPIC', '-O1', '-c', *DEFINES,
        '-I', ROOT / 'src/native/dos/replace/game',
        WORK / 'pic' / (name + '_broken.c'), '-o', obj)
    # link again with the broken object in front: its definitions come first
    out = WORK / 'pic'
    link = run('ninja', '-C', out, '-t', 'commands', 'dune2').strip().split('\n')[-1]
    link = link.removeprefix(': && ').removesuffix(' && :')
    (out / 'broken.c').write_text(harness)
    run('gcc', '-std=c17', '-fPIC', '-O1', '-c', out / 'broken.c', '-o', out / 'broken.o')
    extra = ''.join(' -Wl,--wrap=%s' % w for w in WRAPS)
    link = link.replace(' -o dune2 ', ' -shared -Wl,--allow-multiple-definition -o %s.so broken.o %s%s '
                        % (name + switch[2:], obj.name, extra))
    run('sh', '-c', link, cwd=out)
    return out / (name + switch[2:] + '.so')


if __name__ == '__main__':
    sys.exit(main())
