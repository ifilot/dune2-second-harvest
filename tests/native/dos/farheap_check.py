"""farheap.c against the far heap of the Borland library in the reference,
run under the emulator.

Both heaps are at the same linear address, so pointers are compared as they
are, and after each operation the whole heap region, the low 4 KB (where a
bad pointer leads), the first/last/rover segments, the break and
farcoreleft, and the size of the program's DOS block that brk last asked for
(INT 21h AH=4Ah, which here always succeeds) with dos_rtl_program_paragraphs.
The library's state is set as its start-up leaves it: __psp, __heapbase,
__brklvl, __heaptop. program_size runs the original's start-up to its first
resize of the block.

  python3 tests/native/dos/farheap_check.py
"""
import ctypes as C
import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from dune2_port_emu import Machine  # noqa: E402
from unicorn import UcError  # noqa: E402

HERE = ROOT / 'src/native/dos/engine/memory'
BASE = 0x5000           # the first segment of both heaps
PROGRAM = 0x3d63        # DOS_PROGRAM_PARAGRAPHS


class Differs(Exception):
    pass


def same(what, dos, host):
    if dos != host:
        raise Differs('%s: DOS %r, host %r' % (what, dos, host))


class Info(C.Structure):
    _fields_ = [('ptr', C.c_void_p), ('size', C.c_uint32), ('in_use', C.c_int16)]


def build(directory, name, *defines):
    out = Path(directory) / name
    library_word = Path(directory) / 'word.c'     # the C library's variable
    library_word.write_text('#include <stdint.h>\nuint16_t dos_rtl_program_paragraphs;\n')
    subprocess.run(['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra',
                    '-Werror', *defines, str(HERE / 'farheap.c'), str(HERE / 'farptr.c'),
                    str(library_word), '-o', str(out)], check=True)
    return out


class Pair:
    """The two heaps, fresh."""
    count = 0

    def __init__(self, library, paragraphs):
        self.paragraphs = paragraphs
        m = self.m = Machine()
        psp = BASE - PROGRAM
        self.block = PROGRAM
        for symbol, data in (('__psp', struct.pack('<H', psp)),
                             ('__heapbase', struct.pack('<HH', 0, BASE)),
                             ('__brklvl', struct.pack('<HH', 0, BASE)),
                             ('__heaptop', struct.pack('<HH', 0, BASE + paragraphs))):
            m.write(*m.symbol(symbol), data)
        m.write(m.dgroup, 0x7214, b'\0\0')      # brk's idea of the block's size

        def dos(m):
            same('DOS function', m.reg('ax') >> 8, 0x4a)
            m.set_reg('eflags', m.reg('eflags') & ~1)
            same('resized block', m.reg('es'), psp)
            self.block = m.reg('bx')
        m.on_int = {0x21: dos}
        self.info = m.alloc(1)
        # A fresh copy of the library: its state and dos_memory start at zero.
        Pair.count += 1
        copy = library.with_name('%s.%d' % (library.name, Pair.count))
        copy.write_bytes(library.read_bytes())
        lib = self.lib = C.CDLL(str(copy))
        for name, result, args in (
                ('dos_heap_initialize', None, [C.c_uint16, C.c_uint16]),
                ('dos_farmalloc', C.c_void_p, [C.c_uint32]),
                ('dos_malloc', C.c_void_p, [C.c_uint16]),
                ('dos_farfree', None, [C.c_void_p]),
                ('dos_free', None, [C.c_void_p]),
                ('dos_farrealloc', C.c_void_p, [C.c_void_p, C.c_uint32]),
                ('dos_farcoreleft', C.c_uint32, []),
                ('dos_heapcheck', C.c_int16, []),
                ('dos_farheapwalk', C.c_int16, [C.POINTER(Info)])):
            getattr(lib, name).restype, getattr(lib, name).argtypes = result, args
        self.base = C.addressof(C.c_uint8.in_dll(lib, 'dos_memory'))
        lib.dos_heap_initialize(BASE, paragraphs)

    def host(self, linear):
        return self.base + linear if linear else None

    def linear(self, pointer):
        return pointer - self.base if pointer else 0

    def pointer(self, name, *words):
        ax, dx = self.m.call(name, *words)
        return dx * 16 + ax

    def malloc(self, size, near=False):
        if near:
            dos = self.pointer('_malloc', size)
            got = self.lib.dos_malloc(size)
        else:
            dos = self.pointer('_farmalloc', size & 0xffff, size >> 16)
            got = self.lib.dos_farmalloc(size)
        same('malloc %d' % size, dos, self.linear(got))
        return dos

    def free(self, segment, offset=4, near=False):
        self.m.call('_free' if near else '_farfree', offset, segment)
        linear = segment * 16 + offset
        (self.lib.dos_free if near else self.lib.dos_farfree)(self.host(linear))

    def realloc(self, linear, size):
        dos = self.pointer('_farrealloc', linear & 15, linear >> 4, size & 0xffff, size >> 16)
        got = self.lib.dos_farrealloc(self.host(linear), size)
        same('realloc %d' % size, dos, self.linear(got))
        return dos

    def fill(self, linear, data):
        self.m.write(linear >> 4, linear & 15, data)
        C.memmove(self.base + linear, data, len(data))

    def compare(self, what):
        for start, length in ((BASE * 16, self.paragraphs * 16), (0, 0x1000)):
            dos = self.m.read(start >> 4, start & 15, length)
            host = C.string_at(self.base + start, length)
            if dos != host:
                at = next(i for i in range(length) if dos[i] != host[i])
                raise Differs('%s: byte at %05x is %02x, host %02x'
                              % (what, start + at, dos[at], host[at]))
        cs = self.m.symbol('___first')
        same(what + ' first/last/rover', struct.unpack('<3H', self.m.read(*cs, 6)),
             tuple(C.c_uint16.in_dll(self.lib, 'dos_heap_' + n).value
                   for n in ('first', 'last', 'rover')))
        off, seg = struct.unpack('<HH', self.m.read(*self.m.symbol('__brklvl'), 4))
        same(what + ' break', seg * 16 + off,
             C.c_uint32.in_dll(self.lib, 'dos_heap_break').value)
        same(what + ' program block', self.block,
             C.c_uint16.in_dll(self.lib, 'dos_rtl_program_paragraphs').value)
        ax, dx = self.m.call('_farcoreleft')
        same(what + ' farcoreleft', dx << 16 | ax, self.lib.dos_farcoreleft())

    def check_and_walk(self, what):
        status = self.m.call('_heapcheck')[0]
        same(what + ' heapcheck', status - 0x10000 if status & 0x8000 else status,
             self.lib.dos_heapcheck())
        self.m.write(self.info, 0, bytes(10))
        info = Info()
        for _ in range(2000):
            dos = self.m.call('_farheapwalk', 0, self.info)[0]
            same(what + ' walk', dos, self.lib.dos_farheapwalk(C.byref(info)))
            if dos != 2:
                return
            off, seg, size, used = struct.unpack('<HHIH', self.m.read(self.info, 0, 10))
            same(what + ' walk block', (seg * 16 + off, size, used),
                 (self.linear(info.ptr), info.size, info.in_use))
        raise Differs(what + ': the walk does not end')


def random_size(rng, scale):
    return rng.choice([0, 1, 11, 12, 13, 27, 28, 29, rng.randrange(1, 100),
                       rng.randrange(1, scale), rng.randrange(1, scale),
                       rng.randrange(1, 5 * scale)])


def random_run(library, seed, paragraphs, scale, steps, near=False, reallocs=True):
    rng = random.Random(seed)
    pair = Pair(library, paragraphs)
    live = {}                   # linear address -> size asked for
    pair.check_and_walk('empty')
    for step in range(steps):
        what = 'run %d step %d' % (seed, step)
        choice = rng.random()
        if choice < 0.45 or not live:
            size = random_size(rng, scale)
            got = pair.malloc(size & 0xffff if near else size, near)
            if got:
                live[got] = size & 0xffff if near else size
                pair.fill(got, rng.randbytes(min(live[got], 64)))
        elif choice < 0.75 or not reallocs:
            at = rng.choice(list(live))
            del live[at]
            # Any offset in the segment names the same block: memory_release
            # gives 15 or less for an aligned block or a .COM driver.
            pair.free(at >> 4, rng.choice([4, 4, 4, 0, 15]), near)
        else:
            at = rng.choice(list(live))
            size = random_size(rng, scale)
            if rng.random() < 0.1:
                size = live[at]
            got = pair.realloc(at, size)
            if got or not size:
                del live[at]
            if got:
                live[got] = size
        if rng.random() < 0.03:
            pair.free(0, 0)
        pair.compare(what)
        if step % 7 == 0:
            pair.check_and_walk(what)
    for at in rng.sample(list(live), len(live)):
        pair.free(at >> 4)
        pair.compare('release all')
    pair.check_and_walk('released')
    same('all given back', pair.lib.dos_farcoreleft(), paragraphs * 16 - 16)
    return steps + len(live)


def check_allocate_free(library):
    return (random_run(library, 1, 0x3000, 4000, 600, reallocs=False)
            + random_run(library, 2, 0x200, 600, 600, reallocs=False)
            + random_run(library, 3, 0x3000, 2000, 300, near=True, reallocs=False))


def check_reallocate(library):
    return (random_run(library, 4, 0x3000, 4000, 700)
            + random_run(library, 5, 0x180, 500, 700)
            + random_run(library, 6, 0x3000, 30000, 200))


def check_limits(library):
    pair = Pair(library, 0x3000)
    cases = 0
    for size in (0, 0x2ffec, 0x2fff0, 0x30000, 0xfffec, 0xfffed, 0xffff0, 0x100000,
                 0xffffffec, 0xffffffed, 0xffffffff, 100):
        got = pair.malloc(size)
        pair.compare('size %x' % size)
        if got:
            pair.free(got >> 4)
            pair.compare('free %x' % size)
        cases += 1
    a = pair.malloc(100)
    pair.realloc(a, 0x100000)
    pair.compare('realloc too large')
    pair.realloc(0, 200)
    pair.compare('realloc of null')
    return cases + 2


def check_bad_pointer(library):
    """whole_file_load frees the aligned address of a block, one paragraph
    above it (utility.c:255): the words there are taken for a header."""
    cases = 0
    for data in (bytes(64), struct.pack('<8H', 1, BASE, 0, 0, 0, 0, 0, 0) * 4):
        for blocks in (1, 3):
            pair = Pair(library, 0x400)
            got = [pair.malloc(200) for _ in range(3)][:blocks]
            target = got[-1] if blocks == 1 else got[0]
            pair.fill((target >> 4) * 16 + 16, data)
            pair.free((target >> 4) + 1, 0)
            pair.compare('bad free %d' % cases)
            cases += 1
    return cases


def check_damaged(library):
    """heapcheck of a heap with one header word overwritten."""
    rng = random.Random(7)
    pair = Pair(library, 0x400)
    blocks = [pair.malloc(rng.randrange(1, 300)) for _ in range(9)]
    for at in blocks[1::2]:
        pair.free(at >> 4)
    pair.check_and_walk('undamaged')
    cases = 0
    for at in blocks:
        for offset in (0, 2, 4, 6, 8):
            where = (at >> 4) * 16 + offset
            old = pair.m.read(at >> 4, offset, 2)
            for value in (0, at >> 4, (at >> 4) + 1, BASE, BASE - 1, 0x7fff):
                pair.fill(where, struct.pack('<H', value))
                status = pair.m.call('_heapcheck')[0]
                same('damaged %x+%d=%x' % (at >> 4, offset, value),
                     status - 0x10000 if status & 0x8000 else status, pair.lib.dos_heapcheck())
                cases += 1
            pair.fill(where, old)
    return cases


def check_program_size(library):
    """From the entry of the original to its first resize of its block."""
    m = Machine()
    exe = (ROOT / 'binaries/game-v1.0/DUNE2.EXE').read_bytes()
    ss, sp = struct.unpack_from('<HH', exe, 14)
    ip, cs = struct.unpack_from('<HH', exe, 20)
    psp = m.load - 0x10
    m.write(psp, 0, bytes(256))
    m.set_word(psp, 2, 0xa000)          # the end of memory
    m.set_word(psp, 0x2c, 0x0f00)       # the environment
    m.write(0x0f00, 0, b'PATH=C:\\\0\0\x01\0C:\\DUNE2.EXE\0')
    asked = []

    def dos(m):
        function = m.reg('ax') >> 8
        if function == 0x4a:
            asked.append(m.reg('bx'))
            m.uc.emu_stop()
        elif function == 0x30:
            m.set_reg('ax', 5)
            m.set_reg('bx', 0)
        elif function == 0x35:
            m.set_reg('es', 0)
            m.set_reg('bx', 0)
        elif function != 0x25:
            raise RuntimeError('INT 21h AH=%02X' % function)
    m.on_int = {0x21: dos}
    for name, value in (('cs', m.load + cs), ('ss', m.load + ss), ('sp', sp),
                        ('ds', psp), ('es', psp)):
        m.set_reg(name, value)
    try:
        m.uc.emu_start((m.load + cs) * 16 + ip, 0x10fff0, count=100000)
    except UcError as error:
        raise Differs('start-up: %s' % error)
    if m.error:
        raise m.error
    same('block of the program', asked, [PROGRAM])
    return 1


CHECKS = [check_program_size, check_allocate_free, check_reallocate, check_limits, check_bad_pointer, check_damaged]


def main():
    failed = False
    with tempfile.TemporaryDirectory() as directory:
        library = build(directory, 'farheap.so')
        for check in CHECKS:
            name = check.__name__[6:]
            try:
                print('%-16s %5d operations, identical' % (name, check(library)))
            except Differs as error:
                failed = True
                print('%-16s FAILED: %s' % (name, error))
        broken = build(directory, 'broken.so', '-DFARHEAP_BREAK')
        rejected = []
        for check in CHECKS:
            try:
                check(broken)
            except Differs:
                rejected.append(check.__name__[6:])
        failed |= len(rejected) < 3
        print('rejection: -DFARHEAP_BREAK rejected by %s' % ', '.join(rejected))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
