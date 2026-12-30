"""Compare src/native/dos/engine/video/graphics.c with graphics.asm.

  python3 tests/native/dos/graphics_check.py [family ...]

The original routines run in the bytes of the reference file under the 8086
emulator (tools/dune2_port_emu.py), reached through the entry table in DGROUP
as the program reaches them. The C is built as a shared object with its own dos_memory.
Both get the same memory, segments, globals and arguments. After every call the check compares

  * the 384 KiB from A000:0000 to F000:FFFF, which hold the pages and the
    memory of the caller,
  * the variables that stay in the library between calls,
  * the globals page_selected and page_segments,
  * the result, and for the retrace the order of the port accesses.

The memory goes on from case to case, so a difference cannot be hidden by the
next picture. The random numbers have a fixed seed. Each family also runs with
the C built wrong in one place (GRAPHICS_REJECT) and has to notice.
"""
import ctypes
import itertools
import os
import random
import signal
import struct
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
import slots  # noqa: E402
from dune2_port_emu import Machine  # noqa: E402

BUILD = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/port-graphics'))
PROBE = Path(__file__).with_name('graphics_probe.c')
BUILDS = itertools.count()
SIZE = 0x60000                          # A0000h..FFFFFh
PAGES = [0xA000, 0xB000, 0xC000, 0xD000, 0xE000]
CALLER = 0xF000                         # the memory of the caller
CODE = 0x200A                           # the library, image-relative

# name: offset in the entry table (DS:5D0E), arguments, result.
#   h int, H unsigned, L unsigned long, p far pointer
ENTRIES = {
    'rectangle_copy': (0x00, 'hhhhhhhh', ''),
    'graphics_to_selected': (0x04, 'hhhHp', ''),
    'rectangle_to_page': (0x08, 'hhhHp', ''),
    'page_copy': (0x0c, 'hhp', ''),
    'remap_generate': (0x14, 'pphh', 'p'),
    'rectangle_copy_columns': (0x18, 'hhhhhhhh', ''),
    'page_clear_selected': (0x1c, '', ''),
    'glyph_draw': (0x28, 'hhh', ''),
    'glyph_font_set': (0x2c, '', ''),
    'line_draw': (0x30, 'hhhhh', ''),
    'tile_draw': (0x38, 'hhhh', ''),
    'rectangle_xor': (0x3c, 'hhhhh', ''),
    'graphics_flag_exchange': (0x40, 'h', 'h'),
    'rectangle_fill': (0x44, 'hhhhh', ''),
    'pixel_read': (0x48, 'hh', 'h'),
    'tile_source_set': (0x50, 'hppH', ''),
    'graphics_from_selected': (0x54, 'hhhHp', 'H'),
    'graphics_empty': (0x60, '', ''),
    'graphics_page_exchange': (0x64, 'h', ''),
    'pixel_write': (0x7c, 'hhh', ''),
    'page_window_save': (0x80, '', ''),
    'page_window_restore': (0x90, 'p', ''),
    'rectangle_from_page': (0x9c, 'hhhHp', 'H'),
    'line_clip_bounds_set': (0xa0, 'hhhh', ''),
    'glyph_colors_range_set': (0xac, 'pHH', ''),
    'graphics_zero_result': (0xb4, '', 'L'),
    'tile_size_set': (0xb8, 'hhL', ''),
    'screen_shake': (0xbc, 'h', ''),
    'rectangle_size': (0xc0, 'hH', 'H'),
    'graphics_rect_copy_transparent': (0xc4, 'hhhhhhhh', ''),
}
POINTER_ENTRIES = {name for name in ENTRIES if not name.startswith('graphics_')}
CTYPES = {'h': ctypes.c_int16, 'H': ctypes.c_uint16, 'L': ctypes.c_uint32,
          'p': ctypes.c_void_p, '': None}


class Difference(Exception):
    pass


def build(reject=None):
    BUILD.mkdir(parents=True, exist_ok=True)
    # A new name each time: a library that is already loaded under its name
    # would come back with the variables of the family before.
    out = BUILD / ('graphics-%d-%d.so' % (os.getpid(), next(BUILDS)))
    command = ['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-std=c17', '-Wall', '-Wextra', '-Werror',
               '-o', str(out), str(PROBE)]
    if reject is not None:
        command.append('-DGRAPHICS_REJECT=%d' % reject)
    subprocess.run(command, check=True)
    library = ctypes.CDLL(str(out))
    out.unlink()
    return library


class Pair:
    """The original and the C with the same memory."""

    def __init__(self, seed, reject=None):
        self.random = random.Random(seed)
        self.m = Machine()
        self.fresh = self.m.uc.context_save()
        self.lib = build(reject)
        self.memory = (ctypes.c_uint8 * 0x110000).in_dll(self.lib, 'dos_memory')
        self.base = ctypes.addressof(self.memory)
        table = self.m.symbol('_rectangle_copy')
        self.table = table
        self.functions = {}
        for name, (offset, arguments, result) in ENTRIES.items():
            if name in POINTER_ENTRIES:
                address = ctypes.c_void_p.in_dll(self.lib, name).value
            else:
                address = ctypes.cast(getattr(self.lib, name), ctypes.c_void_p).value
            prototype = ctypes.CFUNCTYPE(CTYPES[result], *[CTYPES[a] for a in arguments])
            self.functions[name] = prototype(address)
        self.segments = (ctypes.c_uint16 * 32).in_dll(self.lib, 'page_segments')
        self.selected = ctypes.c_int16.in_dll(self.lib, 'page_selected')
        self.font = ctypes.c_void_p.in_dll(self.lib, 'font_current')
        self.cases = {}
        self.fill()
        self.arrange()

    # The memory and the globals of both sides.
    def host(self, far):
        """The host address of (segment, offset); 0:0 is null."""
        linear = far[0] * 16 + far[1]
        if linear == 0:
            return None
        if not 0xA0000 <= linear < 0x100000:
            raise ValueError('far pointer outside the shared memory')
        return self.base + linear

    def write(self, far, data):
        self.m.write(far[0], far[1], data)
        ctypes.memmove(self.host(far), bytes(data), len(data))

    def fill(self, zeros=0.3):
        """Random bytes everywhere, a part of them 0."""
        data = bytearray(self.random.randbytes(SIZE))
        cut = int(zeros * 256)
        data = data.translate(bytes(0 if i < cut else i for i in range(256)))
        self.write((0xA000, 0), data)

    def page(self, index, segment):
        seg, off = self.m.symbol('_page_segments')
        self.m.set_word(seg, off + 2 * index, segment)
        self.segments[index] = segment

    def arrange(self, kind='random'):
        """The page table: the arrangement of the game, the one block that
        graphics_initialize divides (the entries it leaves at 0 name a page
        here), or segments at random, with the even and the odd entry
        of a pair apart."""
        for i in range(32):
            if kind == 'game':
                at = [0xA000, 0xA000, 0xB000, 0xB000, 0xBFC0, 0xBFC0, 0xCF60, 0xCF60,
                      0xDEDA, 0xDEDA][i] if i < 10 else 0xE000
            else:
                at = self.random.choice(PAGES)
            self.page(i, at)

    def select(self, page):
        self.selected.value = page
        self.m.set_word(*self.m.symbol('_page_selected'), page)

    def set_font(self, far):
        self.font.value = self.host(far)
        seg, off = self.m.symbol('_font_current')
        self.m.write(seg, off, struct.pack('<HH', far[1], far[0]))

    # Calls.
    def original(self, name, *arguments, limit=80_000_000):
        offset, kinds, result = ENTRIES[name]
        words = []
        for kind, value in zip(kinds, arguments, strict=True):
            if kind == 'p':
                words += [value[1], value[0]]
            elif kind == 'L':
                words += [value & 0xffff, value >> 16]
            else:
                words.append(value & 0xffff)
        at = self.table[1] + offset
        off, seg = struct.unpack('<HH', self.m.read(self.table[0], at, 4))
        ax, dx = self.m.call((seg, off), *words, limit=limit)
        if self.m.reg('ds') != self.m.dgroup:
            raise Difference('DS is not kept')
        if self.m.reg('eflags') & 0x400:
            raise Difference('the direction flag is left set')
        if result == 'h':
            return ax - (ax >> 15 << 16)
        return {'': None, 'H': ax, 'L': dx << 16 | ax, 'p': (dx, ax)}[result]

    def port(self, name, *arguments):
        kinds = ENTRIES[name][1]
        values = []
        for kind, value in zip(kinds, arguments, strict=True):
            if kind == 'p':
                value = self.host(value)
            elif kind == 'h':
                value = (value + 0x8000) % 0x10000 - 0x8000
            elif kind == 'H':
                value &= 0xffff
            values.append(value)
        return self.functions[name](*values)

    def call(self, name, *arguments, count=True):
        """One case: both sides, the results, all memory and variables."""
        want = self.original(name, *arguments)
        got = self.port(name, *arguments)
        what = '%s%r, page %d' % (name, arguments, self.selected.value)
        if ENTRIES[name][2] == 'p':
            # The library's own table: compare what it points to.
            want = self.m.read(want[0], want[1], 256)
            got = ctypes.string_at(got, 256)
        if want != got:
            raise Difference('%s returns %r, original %r' % (what, got, want))
        self.compare(what)
        if count:
            self.cases[name] = self.cases.get(name, 0) + 1
        return want

    def compare(self, what):
        want = self.m.uc.mem_read(0xA0000, SIZE)
        got = memoryview(self.memory).cast('B')[0xA0000:0x100000]
        if got != want:
            at = next(i for i in range(SIZE) if got[i] != want[i])
            raise Difference('%s: byte at linear %05X is %02X, original %02X' % (
                what, 0xA0000 + at, got[at], want[at]))
        code = self.m.load + CODE
        image, mask = (ctypes.c_uint8 * 0x13be)(), (ctypes.c_uint8 * 0x13be)()
        pointers = (ctypes.c_void_p * 3)()
        self.lib.probe_state(image, mask, pointers)
        original = self.m.read(code, 0, 0x13be)
        mask = bytes(mask)
        if any(k and a != b for k, a, b in zip(mask, bytes(image), original)):
            at = next(i for i in range(0x13be) if mask[i] and image[i] != original[i])
            raise Difference('%s: variable at 200A:%04X is %02X, original %02X' % (
                what, at, image[at], original[at]))
        for i, at in enumerate((0x8a, 0x325, 0x329)):
            off, seg = struct.unpack_from('<HH', original, at)
            if seg * 16 + off and pointers[i] != self.host((seg, off)):
                raise Difference('%s: pointer at 200A:%04X differs' % (what, at))
            if seg * 16 + off == 0 and pointers[i] is not None:
                raise Difference('%s: pointer at 200A:%04X is not null' % (what, at))
        if self.m.word(*self.m.symbol('_page_selected')) != self.selected.value & 0xffff:
            raise Difference('%s: page_selected differs' % what)
        if self.m.read(*self.m.symbol('_page_segments'), 64) != bytes(self.segments):
            raise Difference('%s: page_segments differs' % what)

    # Arguments.
    def coordinate(self, limit):
        """A number about 0..limit: inside, at an edge, near it, or anything."""
        kind = self.random.random()
        if kind < 0.55:
            return self.random.randrange(limit)
        if kind < 0.75:
            return self.random.choice((0, 1, -1, limit - 1, limit, limit + 1, limit // 2))
        if kind < 0.95:
            return self.random.randrange(-limit, 2 * limit)
        return self.random.choice((-32768, 32767, self.random.randrange(-32768, 32768)))

    def next_picture(self, i):
        """Now and then new memory, a new page table and a new page."""
        if i % 100 == 0:
            self.fill(self.random.choice((0.0, 0.1, 0.5, 0.9)))
            self.arrange(self.random.choice(('random', 'random', 'game')))
        self.select(self.random.choice((0, 0, 2, 4, 6, 1, 3, 8, 16, 30, 33, -2, 0x7fff)))


# The families. Each gets a Pair and the number of random cases.

def edge_rectangles(width, height):
    """Left, top, width, height at the edges: smallest, widest, past them."""
    for x, w in ((0, 1), (0, width), (width - 1, 1), (width - 1, 2), (1, width), (0, width + 1), (0, 0),
                 (-1, 2), (-1, 1), (-1, width), (width, 1), (0, -1)):
        for y, h in ((0, 1), (0, height), (height - 1, 1), (height - 1, 2), (1, height), (0, height + 1),
                     (-1, 2), (-1, height), (height, 1), (0, -1)):
            yield x, y, w, h


def copies(p, name, count):
    for i, (x, y, w, h) in enumerate(edge_rectangles(320, 200)):
        if name == 'graphics_rect_copy_transparent' and w in (0, 1) and x <= 0 and (w == 0 or x < 0):
            continue                    # width 0 is 65536 pixels a row: below
        p.next_picture(i)
        p.call(name, x, y, 0, 0, w, h, 0, 2)
        p.call(name, 0, 0, x, y, w, h, 2, 4)
    done = 0
    while done < count:
        p.next_picture(done)
        r = p.random
        x, y, tx, ty = (p.coordinate(n) for n in (320, 200, 320, 200))
        w, h = p.coordinate(320), p.coordinate(200)
        # Heights and widths left at 0 loop 65536 times: a few cases below.
        cut_h = h + min(y, 0) + min(ty + min(y, 0), 0)
        cut_w = w + min(x, 0) + min(tx + min(x, 0), 0)
        if cut_h == 0 or cut_w == 0:
            continue
        done += 1
        p.call(name, x, y, tx, ty, w, h, r.randrange(-1, 34), r.randrange(10))
    # A rectangle over itself, in every direction.
    for dx in (-8, -1, 0, 1, 3, 8):
        for dy in (-3, 0, 2):
            p.call(name, 20, 20, 20 + dx, 20 + dy, 60, 40, 2, 2)


def rectangle_copy(p):
    copies(p, 'rectangle_copy', 1500)
    for w in (0, 1, 5, 320):
        p.fill()
        p.call('rectangle_copy', 0, 0, 0, 0, w, 0, 2, 4)
    p.call('rectangle_copy', 3, -5, 7, 9, 2, 5, 2, 4)


def rectangle_copy_transparent(p):
    copies(p, 'graphics_rect_copy_transparent', 700)
    p.fill()
    p.call('graphics_rect_copy_transparent', 5, 5, 9, 9, 0, 1, 2, 4)
    p.call('graphics_rect_copy_transparent', 5, 5, 9, 9, 0, 3, 2, 4)
    p.call('graphics_rect_copy_transparent', 5, 5, 9, 9, 2, 0, 2, 4)


def rectangle_copy_columns(p):
    name = 'rectangle_copy_columns'
    for i, (x, y, w, h) in enumerate(edge_rectangles(40, 200)):
        p.next_picture(i)
        p.call(name, x, y, 0, 0, w, h, 0, 2)
        p.call(name, 0, 0, x, y, w, h, 2, 4)
    for i in range(1500):
        p.next_picture(i)
        r = p.random
        y, h = p.coordinate(200), p.coordinate(200)
        if h == 0:
            h = 1
        p.call(name, p.coordinate(40), p.coordinate(200), p.coordinate(40), y, p.coordinate(40), h,
               r.randrange(-1, 34), r.randrange(10))
    # The height 0 and the height that the cut at row 199 leaves at 0.
    p.fill()
    for arguments in ((0, 0, 0, 0, 1, 0, 2, 4), (0, 0, 39, 199, 40, 2, 2, 4), (3, 5, 4, 199, 2, 100, 4, 2)):
        p.fill()
        p.call(name, *arguments)
    for dx in (-2, 0, 1, 5):
        for dy in (-3, 0, 2):
            p.call(name, 10, 20, 10 + dx, 20 + dy, 12, 40, 2, 2)


def memory_target(p):
    """Room for the largest rectangle, at any offset."""
    return CALLER, p.random.choice((0, 1, 2, 15, p.random.randrange(0x600)))


def rectangle_to_page(p):
    for name in ('rectangle_to_page', 'graphics_to_selected'):
        for i, (x, y, w, h) in enumerate(edge_rectangles(40, 200)):
            p.next_picture(i)
            p.call(name, x, y, w, h, memory_target(p))
        for h in (0, 200, 201, 32768, 65535):
            p.call(name, 0, 0, 40, h, (CALLER, 1))
        for i in range(700):
            p.next_picture(i)
            p.call(name, p.coordinate(40), p.coordinate(200), p.coordinate(40), p.coordinate(200),
                   memory_target(p))
        # From a page to itself: the caller's memory lies in the page.
        p.arrange('game')
        for offset in (0, 1, 7, 319, 321):
            p.call(name, 1, 1, 5, 9, (0xA000, 321 + offset))


def rectangle_from_page(p):
    for name in ('rectangle_from_page', 'graphics_from_selected'):
        for i, (x, y, w, h) in enumerate(edge_rectangles(40, 200)):
            p.next_picture(i)
            p.call(name, x, y, w, h, memory_target(p))
        for h in (0, 200, 201, 32768, 65535):
            p.call(name, 0, 0, 40, h, (CALLER, 1))
        for i in range(700):
            p.next_picture(i)
            p.call(name, p.coordinate(40), p.coordinate(200), p.coordinate(40), p.coordinate(200),
                   memory_target(p))
        p.arrange('game')
        for offset in (0, 1, 7, 319, 321):
            p.call(name, 1, 1, 5, 9, (0xA000, 321 + offset))


def pages(p):
    for i in range(60):
        p.fill()
        p.arrange('game' if i % 3 == 0 else 'random')
        r = p.random
        if i % 5 == 1:
            p.page(r.randrange(8), 0)   # a page without a buffer
        p.call('page_copy', r.randrange(8), r.randrange(8), (0, 0))
    p.arrange('game')
    for source in range(8):
        for target in range(0, 8, 2):
            p.fill()
            p.call('page_copy', source, target, (0, 0))
    p.call('page_copy', 0x7fe3, -30, (0, 0))
    for page in (0, 2, 5, 6, 8, 33, -2):
        p.fill()
        p.select(page)
        p.call('page_clear_selected')
    for page in (0, 2, 3, 4, 6, 34):
        p.fill()
        p.call('graphics_page_exchange', page)


def rectangle_fill(p):
    drawn(p, 'rectangle_fill')


def rectangle_xor(p):
    drawn(p, 'rectangle_xor')


def drawn(p, name):
    for i, (x, y, w, h) in enumerate(edge_rectangles(320, 200)):
        p.next_picture(i)
        p.call(name, x, y, x + w - 1, y + h - 1, p.random.randrange(256))
    for i in range(1500):
        p.next_picture(i)
        x1, x2, y1, y2 = p.coordinate(320), p.coordinate(320), p.coordinate(200), p.coordinate(200)
        if p.random.random() < 0.6:
            x1, x2, y1, y2 = min(x1, x2), max(x1, x2), min(y1, y2), max(y1, y2)
        p.call(name, x1, y1, x2, y2, p.random.randrange(-32768, 32768))


def pixels(p):
    for i in range(1500):
        p.next_picture(i)
        x, y = p.coordinate(320), p.coordinate(200)
        p.call('pixel_read', x, y)
        p.call('pixel_write', x, y, p.random.randrange(-32768, 32768))
    for x in (-1, 0, 319, 320):
        for y in (-1, 0, 199, 200):
            p.write((0xA000, 0), b'\xff' * 0x10000)
            p.call('pixel_read', x, y)
            p.call('pixel_write', x, y, 5)


def make_font(p):
    """A font with random glyphs, somewhere in the memory of the caller."""
    r = p.random
    height = r.choice((1, 4, 8, 11, 19, r.randrange(1, 30)))
    info, glyphs = 14, 20
    widths = glyphs + 512
    rows = widths + 256
    data = bytearray(rows + 512)
    struct.pack_into('<6H', data, 2, 0x500, info, glyphs, widths, 0, rows)
    data[info + 4], data[info + 5] = height, 8
    for c in range(256):
        width = r.choice((1, 2, 3, 6, 8, r.randrange(1, 24)))
        top = r.randrange(height + 1)
        filled = r.randrange(height - top + 1)
        if r.random() < 0.1:
            continue                    # no glyph
        struct.pack_into('<H', data, glyphs + 2 * c, len(data))
        data[widths + c] = width
        data[rows + 2 * c], data[rows + 2 * c + 1] = top, filled
        data += r.randbytes((width + 1) // 2 * filled)
    far = CALLER, r.randrange(16)
    p.write(far, data)
    return far


def text(p):
    r = p.random
    for i in range(3):
        p.call('glyph_draw', 65, 0, 0)  # no font yet
    p.set_font((0, 0))
    p.call('glyph_font_set')
    for i in range(60):
        p.fill()
        p.arrange(r.choice(('random', 'game')))
        p.set_font(make_font(p))
        p.call('glyph_font_set')
        for j in range(50):
            if j % 5 == 0:
                colors = bytes(0 if r.random() < 0.3 else r.randrange(256) for _ in range(16))
                p.write((CALLER, 0xF000), colors)
                p.call('glyph_colors_range_set', (CALLER, 0xF000), *r.choice(
                    ((0, 15), (0, 1), (2, 3), (15, 15), (3, 2), (16, 31),
                     (r.randrange(65536), r.randrange(65536)))))
            p.select(r.choice((0, 2, 4, 6, 9)))
            x, y = p.coordinate(320), p.coordinate(200)
            if r.random() < 0.3:
                x, y = 320 - r.randrange(24), 200 - r.randrange(30)
            p.call('glyph_draw', r.randrange(65536), x, y)
    # A width of 0 counts as 65536 pixels, also in the rows left empty.
    p.fill()
    data = bytearray(0x400)
    struct.pack_into('<6H', data, 2, 0x400, 14, 20, 0x100, 0, 0x180)
    data[18] = 3
    struct.pack_into('<H', data, 20, 0x200)
    data[0x180], data[0x181] = 1, 1
    p.write((CALLER, 0), data)
    p.set_font((CALLER, 0))
    p.call('glyph_font_set')
    p.select(2)
    p.call('glyph_draw', 0, 7, 9)
    # The fonts of the game.
    for path, name in (('DUNE.PAK', 'NEW10P.FNT'), ('DUNE.PAK', 'NEW6P.FNT'), ('DUNE.PAK', 'NEW8P.FNT'),
                       ('DUNE.PAK', 'STD3P.FNT'), ('INTRO.PAK', 'INTRO.FNT')):
        font = pak_member(path, name)
        p.fill()
        p.write((CALLER, 8), font)
        p.set_font((CALLER, 8))
        p.call('glyph_font_set')
        for c in range((struct.unpack_from('<H', font, 8)[0] - struct.unpack_from('<H', font, 6)[0]) // 2):
            p.call('glyph_draw', c, c * 7 % 300, c * 11 % 180)


def pak_member(pak, name):
    data = (ROOT / 'binaries/game-v1.0' / pak).read_bytes()
    at, found = 0, []
    while True:
        offset = struct.unpack_from('<I', data, at)[0]
        if offset == 0 or (found and at >= found[0][1]):
            break
        end = data.index(0, at + 4)
        found.append((data[at + 4:end].decode('latin1'), offset))
        at = end + 1
    found.append(('', len(data)))
    for (entry, start), (_, stop) in zip(found, found[1:]):
        if entry == name:
            return data[start:stop]
    raise KeyError(name)


def endless(p, arguments):
    """Whether the line of the port still runs after a quarter of a second,
    tried in a child process."""
    child = os.fork()
    if child == 0:
        signal.signal(signal.SIGALRM, signal.SIG_DFL)
        signal.setitimer(signal.ITIMER_REAL, 0.25)
        p.port('line_draw', *arguments)
        os._exit(0)
    status = os.waitpid(child, 0)[1]
    return os.WIFSIGNALED(status) and os.WTERMSIG(status) == signal.SIGALRM


def line(p, *arguments):
    """A line, or the divide error of the original, which the port reports by
    not drawing, or a line that never ends. Returns whether it was drawn."""
    try:
        p.original('line_draw', *arguments, limit=1_000_000)
    except RuntimeError as error:
        # The emulator keeps an exception that was not delivered and would turn
        # the next one into a double fault: put its registers back.
        p.m.uc.context_restore(p.fresh)
        if 'INT 00h' in str(error):
            if p.lib.probe_line(*[ctypes.c_int16(a) for a in arguments]):
                raise Difference('line_draw%r is drawn, the original divides by zero' % (arguments,)) from None
            p.compare('line_draw%r after a divide error' % (arguments,))
            p.cases['line_draw, divide error'] = p.cases.get('line_draw, divide error', 0) + 1
            return False
        if 'no return within' in str(error):
            # Cutting goes on for ever: so must the port, or it is wrong.
            if not endless(p, arguments):
                raise Difference('line_draw%r ends, the original does not' % (arguments,)) from None
            p.compare('line_draw%r' % (arguments,))
            p.cases['line_draw, endless'] = p.cases.get('line_draw, endless', 0) + 1
            return False
        raise
    p.port('line_draw', *arguments)
    p.compare('line_draw%r' % (arguments,))
    p.cases['line_draw'] = p.cases.get('line_draw', 0) + 1
    return True


def lines(p):
    r = p.random
    # Every direction and slope from the middle, short and long.
    for reach in (1, 2, 7, 90):
        for dx in (-reach, -reach // 2, -1, 0, 1, reach // 2, reach):
            for dy in (-reach, -reach // 2, -1, 0, 1, reach // 2, reach):
                line(p, 160, 100, 160 + dx, 100 + dy, 77)
    for i in range(6000):
        p.next_picture(i)
        if i % 20 == 0:
            clip = r.choice(((0, 0, 319, 199), (0, 40, 239, 199), (0, 40, 239, 199), (5, 5, 5, 5),
                             (100, 50, 20, 150), None))
            if clip is None:
                x1, x2 = sorted((r.randrange(320), r.randrange(320)))
                y1, y2 = sorted((r.randrange(200), r.randrange(200)))
                clip = x1, y1, x2, y2
            p.call('line_clip_bounds_set', *clip)
        x1, y1, x2, y2 = p.coordinate(320), p.coordinate(200), p.coordinate(320), p.coordinate(200)
        kind = r.random()
        if kind < 0.15:
            y2 = y1
        elif kind < 0.3:
            x2 = x1
        elif kind < 0.4:
            x2, y2 = x1 + (y1 - 50), 50
        line(p, x1, y1, x2, y2, r.randrange(-32768, 32768))
    p.call('line_clip_bounds_set', 0, 0, 319, 199)
    for i in range(1500):
        line(p, *[r.randrange(-32768, 32768) for _ in range(5)])


def tiles(p):
    r = p.random
    numbers, palettes = (CALLER, 0x10), (CALLER, 0x2003)
    for i in range(40):
        p.fill()
        p.arrange(r.choice(('random', 'game')))
        p.write((CALLER, 0x2000), bytes(r.choice((0, 0, r.randrange(256), r.randrange(0x88, 0xa8)))
                                        for _ in range(4100)))
        p.call('tile_source_set', r.randrange(-1, 34) if i % 2 else 5, palettes, numbers, r.randrange(65536))
        size = r.choice((2, 2, 2, 2, 1, 1, 3))
        p.call('tile_size_set', size, size, r.randrange(1 << 32))
        for j in range(60):
            p.select(r.choice((0, 2, 4, 6)))
            number = r.randrange(r.choice((400, 512)))
            column, y = r.randrange(40), r.randrange(201 - 8 * min(size, 2))
            if r.random() < 0.2:        # past the edges, also behind the page
                column, y = r.randrange(-40, 60), r.randrange(207)
            p.call('tile_draw', number, column, y, r.randrange(-8, 40))
    for size in ((2, 1), (1, 2), (3, 3), (4, 4), (127, 127), (2, 2), (0, 0), (-1, -1), (-128, -128), (1, 1),
                 (32767, 32767), (-32768, -32768), (5, 0), (2, 2)):
        p.call('tile_size_set', *size, 0)
        if size not in ((-1, -1), (-128, -128), (-32768, -32768)):
            p.call('tile_draw', 3, 4, 40, 2)
            p.call('tile_draw', 0, 4, 40, 0)
    # The size 0: 256 rows of 256 pairs, behind the page and round again.
    p.call('tile_size_set', 0, 0, 0)
    p.call('tile_draw', 9, 4, 180, 1)


def remap(p):
    r = p.random
    p.call('remap_generate', (0, 0), (CALLER, 0x100), 3, 9)
    for i, name in enumerate((('DUNE.PAK', 'IBM.PAL'), ('DUNE.PAK', 'BENE.PAL'), ('INTRO.PAK', 'INTRO.PAL'))):
        p.write((CALLER, 0x1000), pak_member(*name))
        for color, factor in ((12, 85), (15, 85)):  # as gameinit.c
            p.call('remap_generate', (CALLER, 0x1000), (CALLER, 0x2000 + i), color, factor)
    for i in range(24):
        top = r.choice((64, 64, 16, 256))
        p.write((CALLER, 0x1001), bytes(r.randrange(top) for _ in range(768)))
        output = (0, 0) if i % 6 == 5 else (CALLER, 0x2000)
        p.call('remap_generate', (CALLER, 0x1001), output, r.choice((0, 1, 255, r.randrange(256))),
               r.choice((0, 1, 2, 254, 255, 85, r.randrange(256), 0x1234)))


def sizes(p):
    for columns in (-32768, -1, 0, 1, 2, 39, 40, 41, 32767):
        for rows in (0, 1, 2, 199, 200, 201, 32767, 32768, 65535):
            p.call('rectangle_size', columns, rows)
    for i in range(500):
        p.call('rectangle_size', p.coordinate(40), p.coordinate(200))


def windows(p):
    for i in range(40):
        if p.random.random() < 0.5:
            p.call('page_window_save')
        else:
            p.call('page_window_restore', (CALLER, 5))
    for i in range(40):
        p.call('graphics_flag_exchange', p.random.randrange(-32768, 32768))
    p.call('graphics_empty')
    p.call('graphics_zero_result')


def shake(p, count, waits):
    """screen_shake with a given stream of status bytes; compares the order
    of all port accesses."""
    r = p.random
    status = bytearray()
    for _ in range(64):
        for bit in (0, 8):
            for _ in range(r.randrange(waits) if waits > 1 else 1):
                status.append((r.randrange(256) & ~8) | bit)
    status = bytes(status) + b'\x08\x00'
    p.m.write(0x40, 0x63, b'\xd4\x03')
    at = [0]
    p.m.ports_out.clear()

    def read(port, size):
        value = status[at[0] % len(status)]
        at[0] += 1
        p.m.ports_out.append((port, -size, value))
        return value
    p.m.on_in = read
    want_ax = p.original('screen_shake', count)
    want = [(0x80000000 if size < 0 else 0) | port << 8 | value for port, size, value in p.m.ports_out]
    if any(abs(size) != 1 for _, size, _ in p.m.ports_out):
        raise Difference('a port access that is not a byte')
    log = (ctypes.c_uint32 * (2 * len(want) + 64))()
    kept = ctypes.create_string_buffer(status, len(status))
    ctypes.c_void_p.in_dll(p.lib, 'probe_status').value = ctypes.addressof(kept)
    ctypes.c_void_p.in_dll(p.lib, 'probe_ports').value = ctypes.addressof(log)
    ctypes.c_uint32.in_dll(p.lib, 'probe_status_count').value = len(status)
    ctypes.c_uint32.in_dll(p.lib, 'probe_status_at').value = 0
    counter = ctypes.c_uint32.in_dll(p.lib, 'probe_port_count')
    counter.value = 0
    p.port('screen_shake', count)
    got = list(log[:counter.value])
    if want != got or want_ax is not None:
        raise Difference('screen_shake(%d): %d port accesses, original %d' % (count, len(got), len(want)))
    p.compare('screen_shake(%d)' % count)
    p.cases['screen_shake'] = p.cases.get('screen_shake', 0) + 1


def screen_shake(p):
    for count in (1, 1, 1, 2, 3, 10, 50):
        for waits in (1, 2, 5, 40):
            shake(p, count, waits)
    shake(p, 0, 1)


def startup(p):
    """The module entry is reached by its public name, not by the table."""
    ax, dx = p.m.call('_graphics_startup_entry', 0x1234, 0x5678)
    function = p.lib.graphics_startup_entry
    function.restype, function.argtypes = ctypes.c_uint32, [ctypes.c_void_p]
    if function(None) != (dx << 16 | ax):
        raise Difference('graphics_startup_entry')
    p.compare('graphics_startup_entry')
    p.cases['graphics_startup_entry'] = 1


# family: the routine that runs it, the numbers of the wrong builds.
FAMILIES = {
    'copy': (rectangle_copy, (1,)),
    'copy-transparent': (rectangle_copy_transparent, (2,)),
    'copy-columns': (rectangle_copy_columns, (6,)),
    'to-page': (rectangle_to_page, (4,)),
    'from-page': (rectangle_from_page, (18,)),
    'pages': (pages, (3, 7, 16)),
    'fill': (rectangle_fill, (13,)),
    'xor': (rectangle_xor, (12,)),
    'pixels': (pixels, (14,)),
    'text': (text, (8, 9, 20)),
    'lines': (lines, (10, 19)),
    'tiles': (tiles, (11, 15, 21)),
    'remap': (remap, (5,)),
    'sizes': (sizes, (23,)),
    'windows': (windows, (17,)),
    'shake': (screen_shake, (22,)),
    'startup': (startup, ()),
}


def one(name, number):
    """A family with the sources (number 0) or a wrong build of them:
    (the difference or None, how many cases of each routine, seconds)."""
    start = time.time()
    p = Pair('graphics ' + name, reject=number) if number else Pair('graphics ' + name)
    try:
        FAMILIES[name][0](p)
    except Difference as error:
        return str(error), p.cases, time.time() - start
    return None, p.cases, time.time() - start


def main(names):
    failed = 0
    parts = [(one, name, number) for name in names or FAMILIES for number in (0, *FAMILIES[name][1])]
    done = {part[1:]: result for part, result in zip(parts, slots.each(parts))}
    for name in names or FAMILIES:
        different, cases, seconds = done[name, 0]
        if different is not None:
            print('%-16s DIFFERENT: %s' % (name, different))
            failed = 1
            continue
        noticed = []
        for number in FAMILIES[name][1]:
            if done[name, number][0] is not None:
                noticed.append(number)
            else:
                print('%-16s NOT NOTICED: the wrong build %d' % (name, number))
                failed = 1
        for routine, count in cases.items():
            print('%-16s %-32s %5d cases equal' % (name, routine, count))
        print('%-16s wrong builds noticed: %s; %.1f s' % (name, noticed or 'none made', seconds), flush=True)
    print('graphics_check:', 'FAILED' if failed else 'passed')
    return failed


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
