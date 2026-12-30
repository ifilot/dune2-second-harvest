#!/usr/bin/env python3
"""src/native/dos/engine/video/sprite.c against sprite.asm of the reference
file under the emulator. Also the build and memory helpers of the other
checks of this package (remap, palstep, pagechg, gfxptrs, stiprect).

  PYTHONPATH=... python3 tests/native/dos/sprite_check.py [--draws N]
"""
import ctypes as C
import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from unicorn import UC_HOOK_MEM_WRITE

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from dune2_port_emu import Machine, STACK_SEG  # noqa: E402
import dune2_asset_export as assets  # noqa: E402

VIDEO = ROOT / 'src/native/dos/engine/video'
# Emulator segments of 64 KiB, free of the image (ends near 4C5A), the
# stack (8000) and the stub (9000).
# The same segments are used in the host's dos_memory; the screen is A000.
SCREEN, PAGE, DATA, PRIORITY, COVER, SCRATCH, SHADOW = (
    0xa000, 0x6000, 0x7000, 0x5000, 0xb000, 0xc000, 0xd000)
SLOTS = {0: SCREEN, 2: PAGE, 3: SHADOW, 5: PRIORITY, 7: COVER}

# What sprite_v107_check.py sets for the module and the program of v1.07.
GAME = ROOT / 'binaries/game-v1.0'
DEFINES = []
# The variables of the code segment that live from one draw to the next.
CODE_VARIABLES = {'sprite_wobble_index': 0x4c, 'sprite_wobble_distance': 0x5e,
                  'sprite_dither_step': 0x60, 'sprite_dither_fraction': 0x62}


def frame_offsets(data):
    """The offsets of the frames of an SHP file in it, 0 for an absent one;
    None if the file is not of this form. v1.0: a word per frame, from the
    start of the file."""
    count = struct.unpack_from('<H', data)[0]
    offsets = struct.unpack_from('<%dH' % (count + 1), data, 2)
    return offsets[:count] if offsets[count] == len(data) else None


class Buffer:
    """The 64 KiB of one segment on both sides."""

    def __init__(self, lib, seg):
        self.seg = seg
        self.base = C.addressof((C.c_uint8 * 0x110000).in_dll(lib, 'dos_memory')) + 16 * seg

    def address(self, off=0):
        return self.base + off

    def bytes(self, off=0, count=0x10000):
        return C.string_at(self.base + off, count)

    def load(self, m, data, at=0):
        m.write(self.seg, at, data)
        C.memmove(self.address(at), bytes(data), len(data))

    def compare(self, m, what):
        a, b = self.bytes(), m.read(self.seg, 0, 0x10000)
        if a != b:
            at = next(i for i in range(0x10000) if a[i] != b[i])
            raise Difference('%s differs at %04X: C %02X, original %02X (%d bytes)' % (
                what, at, a[at], b[at], sum(x != y for x, y in zip(a, b))))


def untouched(lib, buffers):
    """C wrote nothing in dos_memory outside the buffers."""
    memory = bytearray((C.c_uint8 * 0x110000).in_dll(lib, 'dos_memory'))
    for seg in buffers:
        memory[16 * seg:16 * seg + 0x10000] = bytes(0x10000)
    if memory != bytes(0x110000):
        raise Difference('C wrote outside the buffers, at %05X' % next(
            i for i, v in enumerate(memory) if v))


class Difference(Exception):
    pass


SHIM = r'''
#include <stdint.h>
_Alignas(16) uint8_t dos_memory[0x110000];
uint16_t page_segments[32];
uint32_t dos_cycles;
void *resource_slot(uint16_t i) { return dos_memory + 16u * page_segments[(i | 1) & 15]; }
void *resource_slot_even(uint16_t i) { return dos_memory + 16u * page_segments[i & 14]; }
uint16_t dos_fp_seg(const void *p) { return (uint16_t)(((const uint8_t *)p - dos_memory) >> 4); }
uint16_t shim_offsets[32768];
uint16_t *page_row_offsets = shim_offsets;
int16_t screen_windows[4096][8];
int16_t graphics_mode, page_selected, retrace_status;

/* decode.asm, format 4, for the check only; the cycles are those of decode.c */
uint16_t resource_decode4(void *source, void *target, uint16_t limit)
{
    const uint8_t *s = source;
    uint8_t *t = target;
    uint16_t at = 0, before = 0, literal = 0;
    dos_cycles += 60;
    for (;;) {
        uint16_t room = (uint16_t)(limit - at), count, from;
        uint8_t c = 0;
        if (at != before) dos_cycles += (literal ? 20u : 26u) + (uint16_t)(at - before);
        literal = 0;
        before = at;
        if (!room) break;
        c = *s++;
        if (!(c & 0x80)) {
            from = (uint16_t)(at - (((c & 15) << 8) | *s++));
            count = (c >> 4) + 3;
        } else if (!(c & 0x40)) {
            if (c == 0x80) break;
            literal = 1;
            count = c & 0x3f;
            if (count > room) count = room;
            while (count--) t[at++] = *s++;
            continue;
        } else {
            count = (c & 0x3f) + 3;
            if (c == 0xfe) {
                uint8_t v;
                count = s[0] | s[1] << 8; v = s[2]; s += 3;
                if (count > room) count = room;
                while (count--) t[at++] = v;
                continue;
            }
            if (c == 0xff) { count = s[0] | s[1] << 8; s += 2; }
            from = s[0] | s[1] << 8; s += 2;
        }
        if (count > room) count = room;
        while (count--) t[at++] = t[from++];
    }
    return at;
}
'''


def build(sources, defines=(), shim=SHIM, name='module'):
    """The C sources and the shim as a shared object."""
    out = Path(tempfile.mkdtemp(prefix='port-sprite-'))
    (out / 'shim.c').write_text(shim)
    so = out / (name + '.so')
    subprocess.run(['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra',
                    '-Werror', '-Wl,--unresolved-symbols=report-all', '-Wl,-z,defs',
                    *['-D' + d for d in defines], *map(str, sources), str(out / 'shim.c'),
                    '-o', str(so)], check=True)
    return C.CDLL(str(so))


class Writes:
    """Every address the original writes."""

    def __init__(self, m):
        self.seen = set()
        m.uc.hook_add(UC_HOOK_MEM_WRITE, self._write)

    def _write(self, _uc, _access, address, size, _value, _user):
        self.seen.update(range(address, address + size))

    def check(self, allowed):
        """allowed: (linear start, length). The stack is always allowed."""
        rest = self.seen
        for start, length in [(STACK_SEG * 16, 0x10000), *allowed]:
            rest = {a for a in rest if not start <= a < start + length}
        self.seen.clear()
        if rest:
            raise Difference('the original wrote at %05X, which is not compared' % min(rest))


def setup(m, lib):
    """Page table and row offsets on both sides."""
    buffers = {seg: Buffer(lib, seg) for seg in (*SLOTS.values(), DATA, SCRATCH)}
    table = (C.c_uint16 * 32).in_dll(lib, 'page_segments')
    seg, off = m.symbol('_page_segments')
    for slot, page_seg in SLOTS.items():
        table[slot] = page_seg
        m.set_word(seg, off + 2 * slot, page_seg)
    rows_off, rows_seg = struct.unpack('<HH', m.read(*m.symbol('_page_row_offsets'), 4))
    words = m.read(rows_seg, rows_off, 0x10000)
    C.memmove((C.c_uint16 * 32768).in_dll(lib, 'shim_offsets'), words, 0x10000)
    return buffers


def signed(v):
    return (v & 0xffff) - 0x10000 if v & 0x8000 else v & 0xffff


def set_window(m, lib, index, x, y, width, height):
    words = [x, y, width, height, 0, 0, 0, 0]
    seg, off = m.symbol('_screen_windows')
    m.write(seg, off + 16 * index, struct.pack('<8h', *map(signed, words)))
    ((C.c_int16 * 8) * 4096).in_dll(lib, 'screen_windows')[index][:] = list(map(signed, words))


def noise(rng, count, zeros=0.0):
    data = bytearray(rng.randbytes(count))
    for i in range(count):
        if zeros and rng.random() < zeros:
            data[i] = 0
    return bytes(data)


# ---- sprites ---------------------------------------------------------------

def encode_rows(rng, width, height, colours, wild):
    rows = bytearray()
    for _ in range(height):
        x = 0
        while x < width:
            if rng.random() < 0.35:
                run = rng.randint(1, width - x)
                if wild and rng.random() < 0.2:
                    run = rng.randint(0, 255)
                run = min(run, 255)
                rows += bytes((0, run))
                x += run if run else 0
            else:
                rows.append(rng.randint(1, colours))
                x += 1
    return bytes(rows)


def pack(rng, raw):
    """A format 4 stream that decodes to raw: literals, fills, copies."""
    out, i = bytearray(), 0
    while i < len(raw):
        kind = rng.randrange(4)
        n = rng.randint(1, min(30, len(raw) - i))
        if kind == 1 and len(set(raw[i:i + n])) == 1:
            out += struct.pack('<BHB', 0xfe, n, raw[i])
        elif kind >= 2 and n >= 3 and raw.find(raw[i:i + n]) < i:
            at = raw.find(raw[i:i + n])
            if kind == 2 and i - at < 0x1000 and n <= 10:
                out += bytes(((n - 3) << 4 | (i - at) >> 8, (i - at) & 0xff))
            else:
                out += struct.pack('<BHH', 0xff, n, at)
        else:
            out += bytes((0x80 | n,)) + raw[i:i + n]
        i += n
    return bytes(out + b'\x80')


def make_sprite(rng, palette, packed, width=None, height=None, wild=False):
    width = width or rng.choice((1, 2, 3, 8, 16, 24, rng.randint(1, 64), rng.randint(200, 400)))
    height = height or rng.choice((1, 2, 3, 16, rng.randint(1, 48)))
    height = min(height, 2000 // width + 4)
    rows = encode_rows(rng, width, height, 15 if palette else 255, wild)
    flags = (1 if palette else 0) | (0 if packed else 2)
    body = pack(rng, rows) if packed else rows
    colours = bytes(rng.randrange(1, 256) for _ in range(16)) if palette else b''
    size = 10 + len(colours) + len(body)
    return struct.pack('<HBHBHH', flags, height, width, height, size, len(rows)) + colours + body


def shp_files_left_out():
    """SHP files real_sprites does not take, with the reason."""
    taken = {f[0] for f in real_sprites()}
    names = {name for pak in GAME.glob('*.PAK')
             for name, _o, _d in assets.parse_pak(pak.read_bytes())
             if name.upper().endswith('.SHP')}
    return sorted(names - taken)


def real_sprites():
    """(name, frame bytes, file bytes, index) of the SHP files."""
    found = []
    for pak in sorted(GAME.glob('*.PAK')):
        for name, _off, data in assets.parse_pak(pak.read_bytes()):
            if not name.upper().endswith('.SHP') or any(f[0] == name for f in found):
                continue
            offsets = frame_offsets(data) if len(data) <= 0xfff0 else None
            if offsets is None:
                continue
            for i, o in enumerate(offsets):
                if o:
                    size = struct.unpack_from('<H', data, o + 6)[0]
                    found.append((name, data[o:o + size], data, i))
    return found


class Sprites:
    def __init__(self, defines=()):
        self.lib = build([VIDEO / 'sprite.c'], [*DEFINES, *defines], name='sprite')
        self.m = m = Machine()
        self.b = setup(m, self.lib)
        self.writes = Writes(m)
        self.cs = m.symbol('_raster_draw')[0]
        lib = self.lib
        self.covered = dict.fromkeys(('drawn', 'left', 'right', 'top', 'bottom'), 0)
        self.draw = lib.raster_draw
        self.draw.restype = None
        self.draw.argtypes = [C.c_int16, C.c_void_p, C.c_int16, C.c_int16, C.c_int16, C.c_int16]
        lib.sprite_scratch_set.argtypes = [C.c_void_p, C.c_uint16]
        lib.sprite_scratch_set(self.b[SCRATCH].address(), 0xfff0)
        m.call('_sprite_scratch_set', 0, SCRATCH, 0xfff0)
        lib.raster_lookup_slots.argtypes = [C.c_int16, C.c_int16]
        lib.raster_lookup_slots(4, 6)
        m.call('_raster_lookup_slots', 4, 6)
        assert C.c_uint16.in_dll(lib, 'raster_lookup_a').value == PRIORITY
        assert C.c_uint16.in_dll(lib, 'raster_lookup_b').value == COVER
        assert m.word(*m.symbol('_raster_lookup_a')) == PRIORITY
        assert m.word(*m.symbol('_raster_lookup_b')) == COVER
        assert C.c_uint16.in_dll(lib, 'sprite_scratch_capacity').value == \
            m.word(*m.symbol('_sprite_scratch_capacity')) == 0xfff0
        self.writes.seen.clear()

    def var(self, name, kind=C.c_uint16):
        return kind.in_dll(self.lib, name)

    def fill(self, rng):
        for seg in (PAGE, PRIORITY, COVER, SCRATCH, DATA):
            self.b[seg].load(self.m, noise(rng, 0x10000, 0.05))

    def count_coverage(self, sprite_at, x, y, window, flags, extra):
        """How many draws wrote pixels, and of those how many were cut at
        each edge of the window."""
        page = PAGE * 16
        if not any(page <= a < page + 0x10000 for a in self.writes.seen):
            return
        self.covered['drawn'] += 1
        _f, height, width = struct.unpack('<HBH', self.b[DATA].bytes(sprite_at, 5))
        if flags & 4:
            width, height = width * extra['sx'] >> 8, height * extra['sy'] >> 8
        wx, wy, ww, wh = ((C.c_int16 * 8) * 4096).in_dll(self.lib, 'screen_windows')[window][:4]
        x, y = signed(x), signed(y)
        if flags & 0x4000:
            x, y = x + wx * 8, y + wy
        if flags & 0x8000:
            x, y = x - (width >> 1), y - (height >> 1)
        for edge, cut in (('left', x < wx * 8), ('right', x + width > (wx + ww) * 8),
                          ('top', y < wy), ('bottom', y + height > wy + wh)):
            self.covered[edge] += cut

    def one(self, sprite_at, x, y, window, flags, extra):
        """One draw of the sprite at DATA:sprite_at; compare all of it.
        extra: the optional arguments as dict."""
        m, b = self.m, self.b
        host, words = [], []
        header = b[DATA].bytes(sprite_at, 10)
        sflags = struct.unpack_from('<H', header)[0]
        eff = flags | (0x400 if sflags & 1 else 0)
        palette_off = sprite_at + 10
        if eff & 0x2000:
            palette_off = extra['palette']
            host.append(C.c_void_p(b[DATA].address(palette_off)))
            words += [palette_off, DATA]
        if eff & 0x100:
            host += [C.c_void_p(b[DATA].address(extra['remap'])), C.c_int(extra['count'])]
            words += [extra['remap'], DATA, extra['count']]
        for bit, key in ((0x1000, 'dither'), (0x800, 'priority')):
            if eff & bit:
                host.append(C.c_int(extra[key]))
                words.append(extra[key])
        if eff & 4:
            host += [C.c_int(extra['sx']), C.c_int(extra['sy'])]
            words += [extra['sx'], extra['sy']]
        self.var('sprite_model_source_bh', C.c_uint8).value = (DATA if sflags & 2 else SCRATCH) >> 8
        self.var('sprite_model_palette_bh', C.c_uint8).value = palette_off >> 8
        m.call('_raster_draw', 2, sprite_at, DATA, x, y, window, flags, *words)
        self.draw(2, b[DATA].address(sprite_at), signed(x), signed(y), window, signed(flags), *host)
        what = 'flags %04X x %d y %d window %d sprite %s %r' % (
            flags, signed(x), signed(y), window, header.hex(), extra)
        for seg, name in ((PAGE, 'page'), (PRIORITY, 'priority'), (COVER, 'cover'),
                          (SCRATCH, 'scratch'), (DATA, 'data')):
            b[seg].compare(m, name + ', ' + what)
        for name, off in CODE_VARIABLES.items():
            if self.var(name).value != m.word(self.cs, off):
                raise Difference('%s: C %04X original %04X, %s' % (
                    name, self.var(name).value, m.word(self.cs, off), what))
        self.count_coverage(sprite_at, x, y, window, flags, extra)
        cs = self.cs * 16
        self.writes.check([(PAGE * 16, 0x10000), (SCRATCH * 16, 0x10000),
                           *((cs + off, 2) for off in CODE_VARIABLES.values()),
                           # and the word behind the distance, as v1.0 writes it
                           (cs + CODE_VARIABLES['sprite_wobble_distance'], 8),
                           # scratch words of resource_decode4
                           (m.symbol('_resource_decode4')[0] * 16 + 0xf8, 10)])


FLAG_BITS = (1, 2, 4, 0x100, 0x200, 0x800, 0x1000, 0x2000, 0x4000, 0x8000)


def random_case(rng, s, sprite_at, flags):
    """Window, position and optional arguments for the sprite there."""
    header = s.b[DATA].bytes(sprite_at, 10)
    _f, height, width = struct.unpack_from('<HBH', header)
    extra = {'palette': 0x8000 + rng.randrange(0x100), 'remap': 0x9000 + rng.randrange(0x100),
             'count': rng.choice((0, 1, 1, 2, 3, 7)), 'dither': rng.choice((0, 1, 77, 128, 256, 511)),
             'priority': rng.randrange(256),
             'sx': rng.choice((0x100, 0x80, 0x200, 1, 0x1ff, 0x300, rng.randint(1, 0x400))),
             'sy': rng.choice((0x100, 0x80, 0x200, 1, 0x1ff, 0x300, rng.randint(1, 0x400)))}
    if flags & 4:
        width = width * extra['sx'] >> 8
        height = height * extra['sy'] >> 8
    wx = rng.choice((0, 0, rng.randrange(40)))
    wy = rng.choice((0, 0, rng.randrange(200)))
    ww = 40 - wx if rng.random() < 0.3 else rng.randint(0, 40 - wx)
    wh = 200 - wy if rng.random() < 0.3 else rng.randint(0, 200 - wy)
    window = rng.randrange(21)
    set_window(s.m, s.lib, window, wx, wy, ww, wh)

    def place(size, start, length):
        low = 0 if flags & 0x4000 else start
        pick = rng.choice((low - size, low - size + 1, low - 1, low, low + 1,
                           low + length - size, low + length - 1, low + length,
                           rng.randint(low - size - 2, low + length + 2),
                           rng.randint(low - size, low + length),
                           rng.randint(low, low + max(length - size, 0))))
        if flags & 0x8000:
            pick += size >> 1
        return pick

    x = place(width, wx * 8, ww * 8)
    y = place(height, wy, wh)
    if rng.random() < 0.01:
        x = rng.choice((-32768, 32767, -20000, 20000))
    return x & 0xffff, y & 0xffff, window, extra


def run_draws(s, count, seed, progress=None):
    rng = random.Random(seed)
    s.fill(rng)
    combos = {}
    for n in range(count):
        if n % 16 == 0:
            s.fill(rng)
            palette, packed = bool(n & 16), bool(n & 32)
            sprite_at = rng.randrange(0x400)
            s.b[DATA].load(s.m, make_sprite(rng, palette, packed, wild=rng.random() < 0.2), sprite_at)
        # every value of the flag bits 0..2 and 8..11 in turn
        flags = (n % 8) | ((n // 8 % 16) << 8 & 0x0b00)
        flags |= sum(b for b in (0x1000, 0x2000, 0x4000, 0x8000) if rng.random() < 0.4)
        x, y, window, extra = random_case(rng, s, sprite_at, flags)
        s.one(sprite_at, x, y, window, flags, extra)
        eff = flags | (0x400 if palette else 0)
        if not extra['count']:
            eff &= ~0x100
        combos.setdefault((eff & 0x0f07), 0)
        combos[eff & 0x0f07] += 1
    return combos


def run_real(s, count, seed):
    rng = random.Random(seed)
    frames = real_sprites()
    s.fill(rng)
    used, n = set(), 0
    step = max(1, len(frames) // count)
    order = list(range(0, len(frames), step))[:count]
    order += [rng.randrange(len(frames)) for _ in range(count - len(order))]
    for n, k in enumerate(order):
        name, frame, _file, index = frames[k]
        if n % 64 == 0:
            s.fill(rng)
        sprite_at = rng.randrange(0x400)
        s.b[DATA].load(s.m, frame, sprite_at)
        flags = sum(b for b in FLAG_BITS if rng.random() < (0.25 if b in (4, 0x800) else 0.4))
        x, y, window, extra = random_case(rng, s, sprite_at, flags)
        s.one(sprite_at, x, y, window, flags, extra)
        used.add(name)
    return len(order), len(used), len(frames), len({f[0] for f in frames})


def run_game_flags(s, seed):
    """Every frame of every SHP once, centred and whole, as the game draws."""
    rng = random.Random(seed)
    s.fill(rng)
    set_window(s.m, s.lib, 0, 0, 0, 40, 200)
    n = 0
    for name, frame, _file, index in real_sprites():
        s.b[DATA].load(s.m, frame, 0x10)
        flags = 0x8000 | 0x4000 | rng.choice((0, 1, 2, 3, 0x100, 0x200, 0x300))
        extra = {'remap': 0x9000, 'count': 1}
        s.one(0x10, 160, 100, 0, flags, extra)
        n += 1
    return n


def selected(data, at, ax, dx):
    """The host address for what sprite_select of the original returned."""
    assert dx in (0, DATA), dx
    # the original adds in 16 bits; the host pointer goes on past 64 KiB
    return data.address(at + ((ax - at) & 0xffff)) if dx else None


def noise_table(rng):
    """64 bytes of noise for sprite_select."""
    return noise(rng, 64, 0.3)


def run_small(s):
    """sprite_select and the header readers."""
    rng = random.Random(5)
    lib, m, data = s.lib, s.m, s.b[DATA]
    lib.sprite_select.restype = C.c_void_p
    lib.sprite_select.argtypes = [C.c_void_p, C.c_int16]
    lib.sprite_flags_get.restype = C.c_int16
    lib.sprite_flags_get.argtypes = [C.c_void_p]
    for f in (lib.sprite_size, lib.sprite_scaled_width, lib.sprite_scaled_height):
        f.restype = C.c_uint16
    lib.sprite_size.argtypes = [C.c_void_p]
    lib.sprite_scaled_width.argtypes = lib.sprite_scaled_height.argtypes = [C.c_void_p, C.c_uint16]
    counts = dict.fromkeys(('sprite_select', 'sprite_flags_get', 'sprite_size',
                            'sprite_scaled_width', 'sprite_scaled_height'), 0)

    def select(at, index):
        ax, dx = m.call('_sprite_select', at, DATA, index)
        got = lib.sprite_select(data.address(at), signed(index))
        assert got == selected(data, at, ax, dx), ('sprite_select', at, index, got, ax, dx)
        counts['sprite_select'] += 1

    files = {name: file for name, _frame, file, _i in real_sprites()}
    for name, file in files.items():
        data.load(m, file, 4)
        count = struct.unpack_from('<H', file)[0]
        for index in [0, 1, count - 1, count, count + 1, 0xffff, 0x8000]:
            select(4, index & 0xffff)
    for _ in range(300):
        data.load(m, noise_table(rng), 0x100)
        data.load(m, struct.pack('<H', rng.choice((0, 1, 8, 0x7fff, 0xffff))), 0x100)
        select(0x100, rng.choice((0, 1, 7, 8, 0xffff, rng.randrange(20))))
    assert m.call('_sprite_select', 0, 0, 0) == (0, 0) and lib.sprite_select(None, 0) is None
    for _ in range(500):
        at = rng.randrange(0x1000)
        data.load(m, noise(rng, 10), at)
        scale = rng.choice((0, 1, 255, 256, 257, 0xffff, rng.randrange(0x10000)))
        assert lib.sprite_flags_get(data.address(at)) == signed(m.call('_sprite_flags_get', at, DATA)[0])
        assert lib.sprite_size(data.address(at)) == m.call('_sprite_size', at, DATA)[0]
        assert lib.sprite_scaled_width(data.address(at), scale) == \
            m.call('_sprite_scaled_width', at, DATA, scale)[0]
        assert lib.sprite_scaled_height(data.address(at), scale) == \
            m.call('_sprite_scaled_height', at, DATA, scale)[0]
        for name in list(counts)[1:]:
            counts[name] += 1
    assert lib.sprite_flags_get(None) == 0 == m.call('_sprite_flags_get', 0, 0)[0]
    assert lib.sprite_size(None) == 0 == m.call('_sprite_size', 0, 0)[0]
    # A null sprite draws nothing.
    s.writes.seen.clear()
    before = s.b[PAGE].bytes()
    m.call('_raster_draw', 2, 0, 0, 10, 10, 0, 0x200)
    s.draw(2, None, 10, 10, 0, 0x200)
    assert s.b[PAGE].bytes() == before
    s.writes.check([])
    return counts


def main():
    draws = int(sys.argv[sys.argv.index('--draws') + 1]) if '--draws' in sys.argv else 6000
    s = Sprites()
    for name, n in run_small(s).items():
        print('%-22s %d cases equal' % (name, n))
    s = Sprites()
    combos = run_draws(s, draws, 1)
    print('%-22s %d synthetic sprites equal (%d combinations of flag bits 0..2 and 8..11, '
          'least %d cases)' % ('raster_draw', draws, len(combos), min(combos.values())))
    n, used, frames, files = run_real(s, draws // 2, 2)
    print('%-22s %d draws of real frames with random flags equal (%d of %d SHP files, '
          '%d frames)' % ('raster_draw', n, used, files, frames))
    print('%-22s %d real frames, each once, equal' % ('raster_draw', run_game_flags(s, 3)))
    print('%-22s of those draws %d wrote pixels, cut at left %d, right %d, top %d, bottom %d' % (
        'raster_draw', *s.covered.values()))
    untouched(s.lib, s.b)
    print('%-22s 1 each, equal (scratch_set, lookup_slots)' % 'other public routines')
    # The check must be able to fail.
    bad = Sprites(['SPRITE_MUTATE_WOBBLE=4'])
    try:
        run_draws(bad, 500, 1)
    except Difference as error:
        print('rejection: wobble index step 4 is rejected (%s...)' % str(error)[:60])
    else:
        raise SystemExit('rejection check failed: the mutated C passed')


if __name__ == '__main__':
    main()
