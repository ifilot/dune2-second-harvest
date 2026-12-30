"""The adaptations of src/dune2/scenes/wsa.c.

Three comparisons:
  borland   the entries that are plain C, original lines against replacement
            text, both compiled by Borland C++ (DOSBox);
  add       the helper wsa_far_add against wsa_add_far_offset of the
            original under the emulator;
  animation whole functions: wsa_open, wsa_display, wsa_frame_count and
            wsa_close of the original (overlay 332A, with the resident
            decoders and drawing) against a STAND-IN host build of wsa.c, on
            the animations of the game's archives. After each call the
            playback buffer, the drawn pages, the result and the file and
            memory calls are compared.

The stand-in build is not the translator: the adapted source is compiled by
gcc after renaming Borland's types (standin() below). Run the same comparison
with the translator's C in its place once there is one.

  python3 tests/native/dos/wsa_inline_check.py
"""
import ctypes as C
import random
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(HERE))
import dune2_asset_export as assets  # noqa: E402
import inline_borland  # noqa: E402
from dune2_port_emu import Machine  # noqa: E402
from savegame_check import load_overlay  # noqa: E402
from unicorn import UC_HOOK_CODE  # noqa: E402

NATIVE = ROOT / 'src/native/dos'
SOURCE = ROOT / 'src/dune2/scenes/wsa.c'
HELPERS = NATIVE / 'replace/scenes/wsa.c'

# (name, first line, last line, replacement text, reason)
ADAPTATIONS = [
    ('W1', 57, 58,
     '    unsigned long frame_data;   /* +0A from the start of the record */\n'
     '    unsigned long offset_table; /* +0E likewise */\n',
     'the record stays 32 bytes; a far pointer does not fit in 4 bytes on the host'),
    ('W2', 183, 183,
     '    record->frame_data = wsa_record_field(record, frame_data);\n',
     'write of frame_data'),
    ('W3', 193, 194,
     '        record->offset_table = wsa_record_field(\n'
     '            record, wsa_add_far_offset(frame_data, record->data_size));\n',
     'write of offset_table'),
    ('W4', 196, 196,
     '        file_read(handle, wsa_record_pointer(record, record->offset_table),\n'
     '                  frame_table_size);\n',
     'read of offset_table'),
    ('W5', 202, 202,
     '                  (char far *)wsa_record_pointer(record, record->offset_table) +\n'
     '                      frame_table_size,\n',
     'read of offset_table'),
    ('W6', 206, 206,
     '        if (wsa_frame_offset(wsa_record_pointer(record, record->offset_table),\n'
     '                             record->frame_count + 1U) !=\n',
     'read of offset_table'),
    ('W7', 268, 268,
     '    count = opaque_record ? record->frame_count : 0;\n',
     'DOS reads 0000:0002 for a null handle before testing it; the host cannot'),
    ('W8', 277, 277,
     '        destination = (char far *)destination + (unsigned int)(y * 320 + x);\n',
     'addition to the offset word of a far pointer'),
    ('W9', 287, 287,
     '                wsa_delta_page(destination,\n'
     '                               wsa_record_pointer(record, record->frame_data),\n'
     '                               record->width,\n',
     'read of frame_data'),
    ('W10', 290, 290,
     '                wsa_delta_xor(destination,\n'
     '                              wsa_record_pointer(record, record->frame_data));\n',
     'read of frame_data'),
    ('W12', 365, 366,
     '    return wsa_far_add(pointer, amount);\n',
     'segment arithmetic'),
    ('W13', 418, 418,
     '    frame_data = wsa_record_pointer(record, record->frame_data);\n',
     'read of frame_data'),
    ('W14', 421, 423,
     '        first = wsa_frame_offset(\n'
     '            wsa_record_pointer(record, record->offset_table), frame);\n'
     '        length = wsa_frame_offset(\n'
     '            wsa_record_pointer(record, record->offset_table), frame + 1) - first;\n'
     '        copy_source = wsa_add_far_offset(\n'
     '            wsa_record_pointer(record, record->offset_table), (long)first);\n',
     'reads of offset_table'),
    ('W15', 445, 445,
     '    resource_decode4(frame_data, wsa_record_pointer(record, record->frame_data),\n'
     '                     record->data_size);\n',
     'read of frame_data'),
    ('W16', 447, 447,
     '        wsa_delta_xor(destination,\n'
     '                      wsa_record_pointer(record, record->frame_data));\n',
     'read of frame_data'),
    ('W17', 449, 449,
     '        wsa_delta_page(destination,\n'
     '                       wsa_record_pointer(record, record->frame_data),\n'
     '                       record->width, 0);\n',
     'read of frame_data'),
]
TEXT = {name: text for name, _, _, text, _ in ADAPTATIONS}

# the emulator's and the host's segments of what the calls work on
BUFFER, BUFFER_BYTES = 0x5000, 0x20000
BACK, SCREEN, PRIORITY, COVER = 0x7000, 0xa000, 0xb000, 0xc000
PAGES = {0: SCREEN, 2: BACK}


class Differs(Exception):
    pass


def same(what, dos, host):
    if dos != host:
        if isinstance(dos, (bytes, bytearray)):
            at = next(i for i in range(len(dos)) if dos[i] != host[i])
            what += ' at %05x' % at
            dos, host = dos[at:at + 8].hex(), host[at:at + 8].hex()
        raise Differs('%s: DOS %r, host %r' % (what, dos, host))


def adapted(mutation=None):
    """wsa.c with the adaptations applied, as the translator will see it."""
    lines = SOURCE.read_text(encoding='latin1').split('\n')
    for name, first, last, text, _ in reversed(ADAPTATIONS):
        if mutation and name == mutation[0]:
            text = text.replace(mutation[1], mutation[2])
            assert text != TEXT[name]
        lines[first - 1:last] = text.rstrip('\n').split('\n')
    return '\n'.join(lines)


PRELUDE = r'''#include <stdint.h>
#include <string.h>
#include "delta.h"
#include "wsaframe.h"
#include "memxfer.h"
#include "decode.h"
#define far
#define FP_OFF dos_fp_off
#define FP_SEG dos_fp_seg
#include "farptr.h"
#pragma pack(push, 1)
#define FILE_READ 1
#define FILE_SEEK_START 0
#define FILE_SEEK_CURRENT 1
#define FILE_SEEK_END 2
#define MEMORY_CLEAR 0x10
#define MEMORY_ALIGNED 0x20
int16_t file_open(const char *name, int16_t mode);
uint32_t file_read(int16_t handle, void *buffer, uint32_t size);
int32_t file_seek(int16_t handle, int32_t offset, int16_t origin);
void file_close(int16_t handle);
int32_t memory_largest_free(void);
void *memory_allocate(uint32_t size, int16_t mode);
void memory_release(void *block);
void *resource_slot_even(uint16_t index);
extern int16_t page_selected;
void *wsa_far_add(const void *pointer, int32_t amount);
uint32_t wsa_record_field(const void *record, const void *pointer);
void *wsa_record_pointer(const void *record, uint32_t field);
'''


def standin(mutation=None):
    """The adapted source as C for gcc: no includes, Borland's integer types
    by their names on the host."""
    text = adapted(mutation)
    text = re.sub(r'(?m)^#include .*$', '', text)
    for old, new in ((r'unsigned long', 'uint32_t'), (r'unsigned int', 'uint16_t'),
                     (r'unsigned char', 'uint8_t'), (r'signed char', 'int8_t'),
                     (r'unsigned', 'uint16_t'), (r'long', 'int32_t'), (r'int', 'int16_t')):
        text = re.sub(r'\b%s\b' % old, new, text)
    assert 'record->frame_data' in text and 'MK_FP' not in text.split('*/', 3)[-1]
    return PRELUDE + text + '\n_Static_assert(sizeof(struct WsaRecord) == 32, "record");\n'


def build(directory, name, mutation=None, defines=()):
    directory = Path(directory)
    source = directory / (name + '.c')
    source.write_text(standin(mutation), encoding='latin1')
    out = directory / (name + '.so')
    include = [str(NATIVE / p) for p in ('scenes', 'engine/memory', 'engine/files')]
    common = ['gcc', '-fPIC', '-fsigned-char', '-fno-strict-aliasing', '-std=c17', '-O1',
              *['-I' + i for i in include], *defines]
    obj = directory / (name + '.o')
    subprocess.run([*common, '-w', '-c', str(source), '-o', str(obj)], check=True)
    others = [HELPERS, HERE / 'wsa_stubs.c'] + [NATIVE / p for p in (
        'scenes/delta.c', 'scenes/wsaframe.c', 'engine/memory/memxfer.c',
        'engine/memory/farptr.c', 'engine/files/decode.c')]
    subprocess.run([*common, '-Wall', '-Wextra', '-Werror', '-shared', str(obj),
                    *map(str, others), '-o', str(out)], check=True)
    return out


class Pair:
    """The original and the host, fresh, with one animation as the file."""
    count = 0

    def __init__(self, library, body):
        m = self.m = Machine()
        self.code = load_overlay(m, 0x332a)
        self.body, self.at, self.log = body, 0, []
        self.largest, self.block = 0x7fffffff, BUFFER
        self.hook()
        Pair.count += 1
        copy = library.with_name('%s.%d' % (library.name, Pair.count))
        copy.write_bytes(library.read_bytes())
        lib = self.lib = C.CDLL(str(copy))
        self.base = C.addressof((C.c_uint8 * 0x110000).in_dll(lib, 'dos_memory'))
        lib.wsa_open.restype = C.c_void_p
        lib.wsa_open.argtypes = [C.c_char_p, C.c_void_p, C.c_int32, C.c_int16]
        lib.wsa_display.restype = C.c_int16
        lib.wsa_display.argtypes = [C.c_void_p] + [C.c_int16] * 5
        lib.wsa_close.argtypes = [C.c_void_p]
        lib.wsa_frame_count.restype = C.c_int16
        lib.wsa_frame_count.argtypes = [C.c_void_p]
        rows_off, rows_seg = struct.unpack('<HH', m.read(*m.symbol('_page_row_offsets'), 4))
        rows = m.read(rows_seg, rows_off, 0x2000)
        self.file = C.create_string_buffer(body, len(body))
        lib.stub_setup(C.create_string_buffer(rows), 0x1000, self.file, len(body))
        windows = m.read(*m.symbol('_screen_windows'), 21 * 16)
        C.memmove((C.c_uint8 * 16).in_dll(lib, 'screen_windows'), windows, len(windows))
        C.c_uint16.in_dll(lib, 'stub_block').value = BUFFER
        seg, off = m.symbol('_page_segments')
        for slot, page in PAGES.items():
            m.set_word(seg, off + 2 * slot, page)
            (C.c_uint16 * 16).in_dll(lib, 'page_segments')[slot] = page
        for name, value in (('_raster_lookup_a', PRIORITY), ('_raster_lookup_b', COVER)):
            m.set_word(*m.symbol(name), value)
            C.c_uint16.in_dll(lib, name[1:]).value = value
        self.name = m.alloc(1)
        m.write(self.name, 0, b'TEST.WSA\0')

    def hook(self):
        """The file and memory routines of the original, answered here."""
        m = self.m

        def arguments(n):
            return struct.unpack('<%dH' % n, m.read(m.reg('ss'), m.reg('sp') + 4, 2 * n))

        def result(value):
            m.set_reg('ax', value & 0xffff)
            m.set_reg('dx', value >> 16 & 0xffff)

        def signed(value):
            return value - (value >> 31 << 32)

        def file_open():
            self.at = 0
            self.log.append((ord('o'), arguments(3)[2], 0, 0))
            result(5)

        def file_close():
            self.log.append((ord('c'), arguments(1)[0], 0, 0))

        def file_seek():
            handle, low, high, origin = arguments(4)
            offset = high << 16 | low
            self.at = (offset + (0, self.at, len(self.body))[origin]) & 0xffffffff
            self.log.append((ord('s'), handle, signed(offset), origin))
            result(self.at)

        def file_read():
            handle, off, seg, low, high = arguments(5)
            size = high << 16 | low
            data = self.body[self.at:self.at + size]
            if data:
                m.write(seg, off, data)
            self.at += len(data)
            self.log.append((ord('r'), handle, signed(size), len(data)))
            result(len(data))

        def largest():
            self.log.append((ord('f'), 0, 0, 0))
            result(self.largest)

        def allocate():
            low, high, mode = arguments(3)
            size = high << 16 | low
            self.log.append((ord('a'), signed(size), mode, 0))
            m.write(self.block, 0, bytes(size))
            result(self.block << 16)

        def release():
            off, seg = arguments(2)
            self.log.append((ord('x'), int(seg * 16 + off == self.block * 16), 0, 0))

        for symbol, routine in (('_file_open', file_open), ('_file_close', file_close),
                                ('_file_seek', file_seek), ('_file_read', file_read),
                                ('_memory_largest_free', largest),
                                ('_memory_allocate', allocate),
                                ('_memory_release', release)):
            seg, off = m.symbol(symbol)
            m.write(seg, off, b'\xcb')          # retf
            m.uc.hook_add(UC_HOOK_CODE, lambda uc, a, s, routine: routine(), routine,
                          seg * 16 + off, seg * 16 + off)

    def fill(self, segment, data):
        self.m.write(segment, 0, data)
        C.memmove(self.base + segment * 16, data, len(data))

    def set_largest(self, value):
        self.largest = value
        C.c_int32.in_dll(self.lib, 'stub_largest_free').value = value

    def call(self, offset, *words):
        ax, dx = self.m.call((self.code, offset), *words, limit=200_000_000)
        return ax, dx

    def align_area(self, record):
        """Copy the original's frame data area to the host; 1 if the two
        differed."""
        size = struct.unpack('<H', self.m.read(record >> 4, (record & 15) + 8, 2))[0]
        off, seg = struct.unpack('<HH', self.m.read(record >> 4, (record & 15) + 10, 4))
        area = seg * 16 + off
        dos = self.m.read(seg, off, size)
        differed = dos != C.string_at(self.base + area, size)
        C.memmove(self.base + area, dos, size)
        return int(differed)

    def compare(self, what, record):
        """The buffer (the two pointer fields by where they point), the
        pages and the calls."""
        dos = bytearray(self.m.read(BUFFER, 0, BUFFER_BYTES))
        host = bytearray(C.string_at(self.base + BUFFER * 16, BUFFER_BYTES))
        if record:
            at = record - BUFFER * 16
            for field, always in ((10, True), (14, bool(dos[at + 31] & 8))):
                off, seg = struct.unpack_from('<HH', dos, at + field)
                value = struct.unpack_from('<I', host, at + field)[0]
                if always:
                    same(what + ' field +%d' % field, seg * 16 + off - record, value)
                    host[at + field:at + field + 4] = dos[at + field:at + field + 4]
        same(what + ' buffer', bytes(dos), bytes(host))
        for segment in (BACK, SCREEN):
            same(what + ' page %x' % segment, self.m.read(segment, 0, 0x10000),
                 C.string_at(self.base + segment * 16, 0x10000))
        logged = C.c_int.in_dll(self.lib, 'stub_logged').value
        rows = (C.c_int32 * 4 * 4096).in_dll(self.lib, 'stub_log')
        same(what + ' calls', self.log, [tuple(rows[i]) for i in range(logged)])
        self.log.clear()
        C.c_int.in_dll(self.lib, 'stub_logged').value = 0


def animations():
    out = []
    for pak in sorted((ROOT / 'binaries/game-v1.0').glob('*.PAK')):
        for name, _, body in assets.parse_pak(pak.read_bytes()):
            if name.endswith('.WSA'):
                out.append((pak.name + '/' + name, body))
    return out


def play(library, label, body, seed, stats):
    """One animation: open, show some frames, close."""
    rng = random.Random(seed)
    pair = Pair(library, body)
    frames, width, height, work = struct.unpack_from('<4H', body)
    frames &= 0x7fff
    buffered = rng.randrange(2)
    first, second = struct.unpack_from('<2I', body, 8)
    span = second - first if first else 0
    least = width * height * buffered + work
    whole = least + len(body) - (span + 8)
    # which memory the caller gives
    how = rng.choice(['caller', 'caller', 'allocate'])
    if how == 'caller':
        capacity = rng.choice([least, least + 1, whole - 1, whole, whole + 100, least - 1])
        capacity = min(capacity, BUFFER_BYTES)
        given = BUFFER
        start = rng.randbytes(min(max(capacity, least), BUFFER_BYTES))
        pair.fill(BUFFER, start)
    else:
        capacity = rng.choice([0, 1, least + 5, whole + 5])
        if whole > BUFFER_BYTES:
            capacity = 1
        given = 0
        pair.set_largest(rng.choice([0x7fffffff, least, whole - 1, least - 1]))
    for segment in (BACK, SCREEN, PRIORITY, COVER):
        pair.fill(segment, rng.randbytes(0x10000))
    what = '%s seed %d' % (label, seed)
    ax, dx = pair.call(0, 0, pair.name, 0, given, capacity & 0xffff, capacity >> 16, buffered)
    dos = dx * 16 + ax
    host = pair.lib.wsa_open(b'TEST.WSA', pair.base + given * 16 if given else None,
                             capacity, buffered)
    same(what + ' wsa_open', dos, host - pair.base if host else 0)
    if dos and pair.m.read(dos >> 4, (dos & 15) + 31, 1)[0] & 0x40:
        # Without a difference 0 wsa_open unpacks what lies behind the frame
        # data area as a packed stream. A back reference in that garbage can
        # leave the segment, where the host's resource_decode4 gives 0 (see
        # decode.c). Nothing reads the area before the next unpacking.
        stats['garbage unpacked differently'] += pair.align_area(dos)
    pair.compare(what + ' open', dos)
    stats['opened' if dos else 'refused'] += 1
    off, seg = dos & 15, dos >> 4
    if dos:
        flags = pair.m.read(seg, off + 31, 1)[0]
        for bit, key in ((4, 'from file'), (8, 'in memory'), (0x10, 'buffered'),
                         (0x20, 'no loop'), (0x40, 'no first')):
            stats[key] += bool(flags & bit)
    same(what + ' frame count', pair.call(0x69e, off, seg)[0],
         pair.lib.wsa_frame_count(host) & 0xffff)
    # a null handle
    same(what + ' null', pair.call(0x453, 0, 0, 0, 0, 0, 0, 0)[0],
         pair.lib.wsa_display(None, 0, 0, 0, 0, 0))
    if not dos:
        return
    for step in range(12):
        frame = rng.choice([0, 1, frames - 1, frames, rng.randrange(frames),
                            rng.randrange(frames), rng.randrange(frames)])
        frame = max(frame, 0)
        x = rng.choice([0, rng.randrange(0, max(1, 321 - width)), rng.randrange(-20, 330)])
        y = rng.choice([0, rng.randrange(0, max(1, 201 - height)), rng.randrange(0, 200)])
        if not flags & 0x10:
            x, y = abs(x), y
        page = rng.choice([0, 2])
        effect = rng.choice([0, 0, rng.randrange(4) << 14 | rng.randrange(256)])
        got = pair.call(0x453, off, seg, frame, x & 0xffff, y & 0xffff, page, effect)[0]
        same('%s display %d' % (what, step), got,
             pair.lib.wsa_display(host, frame, x, y, page, C.c_int16(effect).value) & 0xffff)
        pair.compare('%s display %d (frame %d at %d,%d)' % (what, step, frame, x, y), dos)
        stats['displays'] += 1
    pair.call(0x41e, off, seg)
    pair.lib.wsa_close(host)
    pair.compare(what + ' close', dos)


def check_animation(library, runs=None):
    stats = dict.fromkeys(['opened', 'refused', 'displays', 'from file', 'in memory',
                           'buffered', 'no loop', 'no first',
                           'garbage unpacked differently'], 0)
    files = animations()
    number = 0
    for index, (label, body) in enumerate(files):
        for variant in range(4):
            if runs is not None and number >= runs:
                return len(files), stats
            play(library, label, body, 4 * index + variant, stats)
            number += 1
    return len(files), stats


def check_add(library):
    pair = Pair(library, b'')
    pair.lib.wsa_far_add.restype = C.c_void_p
    pair.lib.wsa_far_add.argtypes = [C.c_void_p, C.c_int32]
    rng = random.Random(3)
    edges = [0, 1, 15, 16, 0x20, 0xffff, 0x10000, 0x1ffff, -1, -16, -0x20, -0x10000]
    cases = 3000
    for i in range(cases):
        seg = rng.randrange(0x3000, 0x9000)
        off = rng.choice([0, 4, 15, rng.randrange(0x10000 - 16)])
        amount = edges[i] if i < len(edges) else rng.randrange(-0x20000, 0x40000)
        ax, dx = pair.call(0x6c9, off, seg, amount & 0xffff, amount >> 16 & 0xffff)
        got = pair.lib.wsa_far_add(pair.base + seg * 16 + off, amount)
        same('add %04x:%04x %d' % (seg, off, amount), (dx * 16 + ax) & 0xfffff,
             (got - pair.base) & 0xfffff)
    return cases


# ---------------------------------------------------------------- Borland

def original(first, last):
    return inline_borland.lines('scenes/wsa.c', first, last)


RECORD = r'''#include <stdio.h>
#include <stddef.h>
struct WsaRecord {
    unsigned int current_frame;
    unsigned int frame_count;
    unsigned int width, height;
    unsigned int data_size;
@BODY@    char name[13];
    signed char flags;
};
int main(void)
{
    struct WsaRecord r;
    printf("%u %u %u %u %u %u\n", sizeof r, offsetof(struct WsaRecord, frame_data),
           offsetof(struct WsaRecord, offset_table), sizeof r.frame_data,
           offsetof(struct WsaRecord, name), offsetof(struct WsaRecord, flags));
    return 0;
}
'''

COUNT = r'''#include <stdio.h>
struct WsaRecord { unsigned int current_frame, frame_count; };
static struct WsaRecord record_of_test;
static int run(void far *opaque_record, int frame)
{
    struct WsaRecord far *record;
    int count;
    record = (struct WsaRecord far *)opaque_record;
@BODY@    if (opaque_record == 0 || count <= frame) return 0;
    return count;
}
int main(void)
{
    static const unsigned counts[] = {0, 1, 2, 100, 0x7fff, 0x8000, 0xffff};
    static const int frames[] = {0, 1, 99, 100, 0x7fff, -1, -32767 - 1};
    int i, j;
    for (i = 0; i < 7; i++)
        for (j = 0; j < 7; j++) {
            record_of_test.frame_count = counts[i];
            printf("%d %d\n", run(&record_of_test, frames[j]), run(0, frames[j]));
        }
    return 0;
}
'''

DESTINATION = r'''#include <stdio.h>
#include <dos.h>
static void run(int x, int y, unsigned segment, unsigned offset)
{
    void far *destination;
    destination = MK_FP(segment, offset);
@BODY@    printf("%04x %04x\n", FP_SEG(destination), FP_OFF(destination));
}
int main(void)
{
    static const int values[] = {0, 1, 7, 199, 200, 204, 205, 319, 320, 1000,
                                 0x7fff, -1, -320, -32767 - 1};
    int i, j;
    for (i = 0; i < 14; i++)
        for (j = 0; j < 14; j++) {
            run(values[i], values[j], 0xa000, 0);
            run(values[i], values[j], 0x1234, 0xfff0);
        }
    return 0;
}
'''

def check_borland():
    options = '-ml'
    sites = (
        ('W1', RECORD, (57, 58), ('unsigned long offset_table', 'unsigned offset_table')),
        ('W7', COUNT, (268, 268), ('frame_count :', 'frame_count + 1 :')),
        ('W8', DESTINATION, (277, 277), ('320', '321')),
    )
    ok = True
    for name, program, (first, last), (old, new) in sites:
        ok &= inline_borland.compare('wsa.c:%d' % first, program, original(first, last),
                                     TEXT[name], TEXT[name].replace(old, new), options)
    return ok


def main():
    for name, first, last, text, reason in ADAPTATIONS:
        inline_borland.in_table(text)
    failed = not check_borland()
    with tempfile.TemporaryDirectory() as directory:
        library = build(directory, 'wsa')
        print('add: wsa_far_add, %d cases, identical' % check_add(library))
        try:
            files, stats = check_animation(library)
            print('animation (stand-in build): %d files; %s; identical'
                  % (files, ', '.join('%s %d' % item for item in stats.items())))
        except Differs as error:
            failed = True
            print('animation: FAILED: %s' % error)
        for label, mutation, defines in (
                ('helper -DWSA_BREAK', None, ('-DWSA_BREAK',)),
                ('W8 320 -> 321', ('W8', '320', '321'), ()),
                ('W7 frame_count -> + 1', ('W7', 'frame_count :', 'frame_count + 1 :'), ())):
            broken = build(directory, 'broken%d' % len(label), mutation, defines)
            try:
                check_animation(broken, 40)
                failed = True
                print('rejection: %s NOT rejected' % label)
            except Differs:
                print('rejection: %s rejected' % label)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
