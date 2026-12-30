"""replace/game/savegame.c and loadgame.c against the original's routines.

The overlays of savegame.c (stub segment 330B) and loadgame.c (32C3) are
taken from the reference file, placed in free memory and relocated as the
overlay manager does (segment words through the FBOV directory), and the
original load_units, load_structures, load_teams and save_... run there under
the emulator, on the resident pools. The host's C does the same from the same
bytes, with the three program scripts at the same addresses. Compared: every
loaded record (the script position as an address) and the saved bytes.

The pools of the host are stand-ins (savegame_stubs.c): records by number,
lists in pool order. structure_can_upgrade is answered on the host with what
the original's gives for the record DOS loaded.

  python3 tests/native/dos/savegame_check.py [save file ...]

Without arguments the saves of tests/native/fixtures are used, then records
with random contents. More save files of v1.0 can be named.
"""
import ctypes as C
import os
import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from dune2_port_emu import Machine  # noqa: E402
from dune2_structure import parse  # noqa: E402

SOURCES = ['src/native/dos/replace/game/savegame.c', 'src/native/dos/replace/game/loadgame.c',
           'src/native/dos/engine/memory/farptr.c', 'tests/native/dos/savegame_stubs.c']
EXE = (ROOT / 'binaries/game-v1.0/DUNE2.EXE').read_bytes()

# chunk: DOS size, host size, offset of Script, pool size, name of the
# routines, far pointer of the pool, number of its program script (0 unit,
# 1 building, 2 team)
KINDS = {
    b'UNIT': (128, 136, 0x12, 102, 'units', '_unit_pool', 0),
    b'BLDG': (88, 96, 0x12, 82, 'structures', '_structure_pool', 1),
    b'TEAM': (83, 91, 0x1e, 16, 'teams', '_team_pool', 2),
}
SCRIPTS = ('unit_script', 'build_script', 'team_script')

# What differs in v1.07 (savegame_v107_check.py sets these): the stub
# segments of loadgame.c and savegame.c, the offsets of their routines, the
# switch of the host's C, and records with numbers outside their pool.
LOAD_STUB, SAVE_STUB = 0x32c3, 0x330b
LOAD_OFFSETS = {'units': 0x3a5, 'structures': 0x41d, 'teams': 0x4b2}
SAVE_OFFSETS = {'units': 0x37e, 'structures': 0x406, 'teams': 0x48b}
DEFINES = []
V107 = False
OUTSIDE = True      # of v1.07: whether the random records have such numbers


class Differs(Exception):
    pass


def same(what, dos, host):
    if dos != host:
        if isinstance(dos, bytes) and len(dos) == len(host):
            at = next(i for i in range(len(dos)) if dos[i] != host[i])
            what += ' byte %d' % at
            dos, host = dos[at:at + 8].hex(), host[at:at + 8].hex()
        raise Differs('%s: DOS %r, host %r' % (what, dos, host))


def build(directory, name, *defines):
    out = Path(directory) / name
    subprocess.run(['gcc', '-shared', '-fPIC', '-fsigned-char', '-std=c17', '-O1', '-Wall',
                    '-Wextra', '-Werror', *DEFINES, *defines, *(str(ROOT / s) for s in SOURCES),
                    '-o', str(out)], check=True)
    return out


def load_overlay(m, stub):
    """Put the overlay of the stub segment `stub` into memory; its segment."""
    fbov = parse(EXE, expected_sha256=None)['fbov']   # Machine pins the file
    rows = fbov['directory_entries']
    header = struct.unpack_from('<HHIHHHH', EXE, 0x4c00 + stub * 16)
    body, size, fixups = header[2], header[3], header[4]
    payload = EXE.rindex(b'FBOV') + 16
    code = bytearray(EXE[payload + body:payload + body + size])
    for (where,) in struct.iter_unpack('<H', EXE[payload + body + size:payload + body + size + fixups]):
        word = struct.unpack_from('<H', code, where)[0]
        if word & 7:
            raise ValueError('a tagged overlay relocation at %04x' % where)
        struct.pack_into('<H', code, where, m.load + rows[word >> 3]['word0'])
    segment = m.alloc((size + 15) // 16)
    m.write(segment, 0, code)
    return segment


class Pair:
    count = 0

    def __init__(self, library, data):
        """data: (segment, offset) of the three program scripts' data."""
        m = self.m = Machine()
        self.load_code = load_overlay(m, LOAD_STUB)
        self.save_code = load_overlay(m, SAVE_STUB)
        self.pools = {}
        for tag, (size, _, _, count, _, symbol, _) in KINDS.items():
            seg = m.alloc(count * size // 16 + 1)
            self.pools[tag] = seg
            m.write(*m.symbol(symbol), struct.pack('<HH', 0, seg))
        houses = m.alloc(6 * 66 // 16 + 1)
        m.write(*m.symbol('_house_pool'), struct.pack('<HH', 0, houses))
        # save_game suspends the checks: then the lists give off-map records too
        m.write(*m.symbol('_checks_suspended'), b'\1\0')
        Pair.count += 1
        copy = library.with_name('%s.%d' % (library.name, Pair.count))
        copy.write_bytes(library.read_bytes())
        lib = self.lib = C.CDLL(str(copy))
        self.base = C.addressof(C.c_uint8.in_dll(lib, 'dos_memory'))
        for name, (seg, off) in zip(SCRIPTS, data):
            symbol_seg, symbol_off = m.symbol('_' + name)
            m.write(symbol_seg, symbol_off + 4, struct.pack('<HH', off, seg))
            C.c_void_p.from_buffer((C.c_uint8 * 16).in_dll(lib, name), 8).value = (
                self.base + seg * 16 + off)
        for kind in ('units', 'structures', 'teams'):
            getattr(lib, 'load_' + kind).argtypes = [C.c_void_p, C.c_uint16]
            save = getattr(lib, 'save_' + kind)
            save.argtypes, save.restype = [C.c_void_p], C.c_uint16

    def host_pool(self, tag):
        _, host, _, count, kind, _, _ = KINDS[tag]
        return (C.c_uint8 * (host * count)).in_dll(self.lib, kind[:-1] + '_records')

    def host_record(self, tag, index):
        """The host record as DOS would hold it."""
        size, host, at, _, _, _, _ = KINDS[tag]
        record = bytes(self.host_pool(tag))[index * host:(index + 1) * host]
        instruction, image = struct.unpack_from('<QQ', record, at)
        _, _, _, _, _, _, script = KINDS[tag]
        symbol = C.addressof((C.c_uint8 * 1).in_dll(self.lib, SCRIPTS[script]))
        if image:
            same('%s %d image' % (tag, index), symbol, image)
        linear = instruction - self.base if instruction else 0
        return record[:at], linear, bool(image), record[at + 16:]

    def compare_records(self, tag):
        size, _, at, count, _, _, script = KINDS[tag]
        dos = self.m.read(self.pools[tag], 0, size * count)
        image = self.m.symbol('_' + SCRIPTS[script])
        for i in range(count):
            record = dos[i * size:(i + 1) * size]
            head, linear, has_image, rest = self.host_record(tag, i)
            off, seg, image_off, image_seg = struct.unpack_from('<4H', record, at)
            what = '%s %d' % (tag.decode(), i)
            same(what + ' head', record[:at], head)
            same(what + ' instruction', seg * 16 + off, linear)
            same(what + ' image', (image_seg, image_off) == image, has_image)
            same(what + ' rest', record[at + 8:], rest)

    def load(self, tag, chunk):
        """Both loaders on the payload of one chunk, pools cleared before."""
        size, _, _, count, kind, _, _ = KINDS[tag]
        m = self.m
        m.write(self.pools[tag], 0, bytes(count * size))
        C.memset(self.host_pool(tag), 0, C.sizeof(self.host_pool(tag)))
        source = m.alloc(len(chunk) // 16 + 1)
        m.write(source, 0, chunk)
        m.call((self.load_code, LOAD_OFFSETS[kind]), 0, source, len(chunk))
        if tag == b'BLDG':
            answers = (C.c_uint8 * count).in_dll(self.lib, 'can_upgrade')
            for i in range(count):
                if m.read(self.pools[tag], i * size + 4, 1)[0] & 1:
                    answers[i] = m.call('_structure_can_upgrade', i * size, self.pools[tag])[0] != 0
        buffer = C.create_string_buffer(chunk, len(chunk) + 1)
        getattr(self.lib, 'load_' + kind)(buffer, len(chunk))
        self.compare_records(tag)

    def save(self, tag):
        size, _, _, count, kind, _, _ = KINDS[tag]
        m = self.m
        target = m.alloc(size * count // 16 + 2, 0x55)
        used = m.call((self.save_code, SAVE_OFFSETS[kind]), 0, target)[0]
        buffer = C.create_string_buffer(b'\x55' * (size * count + 32), size * count + 32)
        got = getattr(self.lib, 'save_' + kind)(buffer)
        same(kind + ' saved length', used, got)
        dos = m.read(target, 0, used + 16)
        same(kind + ' saved bytes', dos, buffer.raw[:used + 16])
        return dos[:used]


def chunks(data):
    """The chunks of a saved game: tag -> payload."""
    if data[:4] != b'FORM' or data[8:12] != b'SCEN':
        raise ValueError('not a saved game')
    at, found = 12, {}
    while at + 8 <= len(data):
        if data[at:at + 4] == bytes(4):
            at += 4
            continue
        length = struct.unpack_from('>I', data, at + 4)[0]
        found[data[at:at + 4]] = data[at + 8:at + 8 + length]
        at += 8 + length + (length & 1)
    return found


SCRIPT_DATA = ((0x6000, 0), (0x6400, 0), (0x6801, 6))


def recount_lists(pair):
    for name in ('_unit_recount', '_structure_recount', '_team_recount'):
        pair.m.call(name)


def round_trip(library, path):
    """A saved game: load and save in both, and compare with the file."""
    pair = Pair(library, SCRIPT_DATA)
    found = chunks(path.read_bytes())
    lines = []
    for tag in KINDS:
        size, _, at, _, _, _, _ = KINDS[tag]
        chunk = found.get(tag, b'')
        if not chunk:
            continue
        pair.load(tag, chunk)
        saved = pair.save(tag)
        same(tag.decode() + ' length against the file', len(chunk), len(saved))
        before = {chunk[i:i + 2]: chunk[i:i + size] for i in range(0, len(chunk), size)}
        after = {saved[i:i + 2]: saved[i:i + size] for i in range(0, len(saved), size)}
        same(tag.decode() + ' record numbers', sorted(before), sorted(after))
        # What the original's loader and writer change (host and DOS agree
        # on it, save above): the loader clears delay and frame_delay and may
        # set upgrade_left; the script position keeps only its low word, and
        # that of a stopped script (0 or 8000h) can change.
        changed = {}
        for key, old in before.items():
            new = after[key]
            expect = bytearray(old)
            if V107 and tag == b'UNIT':
                expect[9] |= (1 << (old[8] & 31)) & 0xff    # seen by its own house
            if tag == b'UNIT':
                expect[0x10:0x12] = bytes(2)
                expect[0x70:0x72] = bytes(2)
            if tag == b'BLDG' and old[0x4f] == 0:
                expect[0x4f] = new[0x4f]
            if tag != b'TEAM':
                for field, at_ in (('delay', 0x10), ('frame_delay', 0x70), ('upgrade_left', 0x4f)):
                    if at_ < size and expect[at_] != old[at_]:
                        changed[field] = changed.get(field, 0) + 1
            was = struct.unpack_from('<HH', old, at)
            now = struct.unpack_from('<HH', new, at)
            if was != now:
                if was[0] != now[0] and was[0] & 0x7fff:
                    raise Differs('%s record %d: script word %04x saved as %04x'
                                  % (tag.decode(), key[0], was[0], now[0]))
                kind_ = 'stopped script' if was[0] != now[0] else 'high word of the script position'
                changed[kind_] = changed.get(kind_, 0) + 1
                expect[at:at + 4] = new[at:at + 4]
            same('%s record %d against the file' % (tag.decode(), key[0]), bytes(expect), new)
        ordered = ([chunk[i:i + 2] for i in range(0, len(chunk), size)]
                   == [saved[i:i + 2] for i in range(0, len(saved), size)])
        note = ', '.join('%s in %d' % item for item in sorted(changed.items()))
        lines.append('%s %d, %s%s' % (
            tag.decode(), len(before),
            'bytes as in the file' if chunk == saved else 'differs from the file by ' + note
            if note else 'equal by record', '' if ordered else ' (another order)'))
    return lines


def random_records(rng, tag, how_many):
    size, _, at, count, _, _, _ = KINDS[tag]
    out = b''
    for index in rng.sample(range(min(count, 79)), how_many):
        record = bytearray(rng.randbytes(size))
        struct.pack_into('<H', record, 0, index)
        if tag == b'TEAM':
            struct.pack_into('<H', record, 2, 1)
        else:
            struct.pack_into('<H', record, 4, rng.getrandbits(16) | 1)
        if tag == b'BLDG':
            record[2] = rng.randrange(19)       # type
            record[8] = rng.randrange(6)        # owner
            record[0x4e] = rng.randrange(4)     # upgrade_level
            record[0x4f] = rng.choice([0, 0, 1, 100])
        word = rng.choice([0, 1, 2, 0x100, rng.randrange(2000), 0x7ff8, 0x7fff, 0x8000,
                           0x8001, 0xfffe, 0xffff, rng.getrandbits(16)])
        struct.pack_into('<HH', record, at, word, rng.getrandbits(16))
        if V107:
            if rng.randrange(6) == 0:           # a script that stands still
                struct.pack_into('<HH', record, at, 0, 0)
            if rng.randrange(8) == 0 and OUTSIDE:   # no such record
                struct.pack_into('<H', record, 0, rng.choice([count, count + 1, 200, 0xffff, 0x8000]))
        out += bytes(record)
    return out


def check_random(library):
    rng = random.Random(5)
    total = 0
    for run in range(60):
        data = [(0x6000 + rng.randrange(3) + 0x400 * k, rng.choice([0, 0, 2, 6, 14]))
                for k in range(3)]
        pair = Pair(library, data)
        for tag in KINDS:
            how_many = rng.randrange(1, min(KINDS[tag][3], 20))
            pair.load(tag, random_records(rng, tag, how_many))
            pair.save(tag)
            total += how_many
    return total


def check_stopped(library):
    """save of records whose instruction is null, as the game leaves them."""
    cases = 0
    for seg_low in (0, 1, 2, 3):
        for off in (0, 2, 8):
            data = [(0x6000 + seg_low + 0x400 * k, off) for k in range(3)]
            pair = Pair(library, data)
            for tag in KINDS:
                size, host, at, _, kind, _, script = KINDS[tag]
                pair.load(tag, random_records(random.Random(cases), tag, 3))
                dos = bytearray(pair.m.read(pair.pools[tag], 0, size * KINDS[tag][3]))
                pool = pair.host_pool(tag)
                for i in range(KINDS[tag][3]):
                    dos[i * size + at:i * size + at + 4] = bytes(4)
                    pool[i * host + at:i * host + at + 8] = bytes(8)
                pair.m.write(pair.pools[tag], 0, dos)
                pair.save(tag)
                cases += 3
    return cases


def main():
    failed = False
    if not sys.argv[1:]:
        os.chdir(ROOT)
    saves = [Path(p) for p in sys.argv[1:]] or sorted(
        Path('tests/native/fixtures').glob('*.dat'))
    with tempfile.TemporaryDirectory() as directory:
        library = build(directory, 'save.so')
        for path in saves:
            try:
                print('%s: %s' % (path, '; '.join(round_trip(library, path))))
            except Differs as error:
                failed = True
                print('%s: FAILED: %s' % (path, error))
        checks = [check_random, check_stopped]
        for check in checks:
            name = check.__name__[6:]
            try:
                print('%s: %d records, identical' % (name, check(library)))
            except Differs as error:
                failed = True
                print('%s: FAILED: %s' % (name, error))
        for switch in ('-DSAVEGAME_BREAK', '-DLOADGAME_BREAK'):
            broken = build(directory, switch[2:] + '.so', switch)
            rejected = []
            for check in checks:
                try:
                    check(broken)
                except Differs:
                    rejected.append(check.__name__[6:])
            failed |= not rejected
            print('rejection: %s rejected by %s' % (switch, ', '.join(rejected) or 'NOTHING'))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
