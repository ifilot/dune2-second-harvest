"""xms.c against the reference, run under the emulator.

1. xms.asm without a driver: INT 2Fh answers that there is none, and
   xms_driver_find is compared (result, _xms_entry, every byte of DGROUP).
   The other routines, which the program cannot reach then, are compared
   with the original calling a driver that refuses everything: result, the
   errors reported to pool_error_report, every byte of DGROUP.
2. The host pool (-DDOS_HOST_POOL) against xmspool.c of the original, with an
   XMS driver emulated here: random allocations and releases, and after each
   the results, the descriptors and every block header of the pool.

  python3 tests/native/dos/xms_check.py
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

SOURCE = ROOT / 'src/native/dos/engine/memory/xms.c'
NONE = 1


class Differs(Exception):
    pass


def same(what, dos, host):
    if dos != host:
        raise Differs('%s: DOS %r, host %r' % (what, dos, host))


# What xmspool.c and file.c would give the C.
NO_POOL_STUBS = '''#include <stdint.h>
uint32_t xms_entry;
uint16_t xms_umb_address, xms_umb_paragraphs;
uint8_t pool_handle_info[4];
int stub_reports, stub_error;
void pool_error_report(int16_t error) { stub_reports++; stub_error = error; }
'''
POOL_STUBS = '''#include <stdint.h>
uint32_t stub_preload;
uint32_t file_preload_size(uint32_t limit)
{ return stub_preload > limit ? limit : stub_preload; }
'''


def build(directory, name, stubs, *defines):
    out = Path(directory) / name
    extra = Path(directory) / (name + '.stubs.c')
    extra.write_text(stubs)
    subprocess.run(['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra',
                    '-Werror', *defines, str(SOURCE), str(extra), '-o', str(out)], check=True)
    return C.CDLL(str(out))


def stub(m, interrupt):
    """A far routine that reaches on_int: INT n, RETF."""
    seg = m.alloc(1)
    m.write(seg, 0, bytes([0xcd, interrupt, 0xcb]))
    return seg


def patch(m, name, interrupt):
    seg, off = m.symbol(name)
    m.write(seg, off, bytes([0xcd, interrupt, 0xcb]))


# ---- 1. xms.asm -------------------------------------------------------------

# name, result type, argument types, argument words
SERVICES = [
    ('xms_version', C.c_uint16, [], []),
    ('xms_free_query', C.c_uint16, [C.c_int16], [0]),
    ('xms_free_query', C.c_uint16, [C.c_int16], [1]),
    ('xms_allocate', C.c_uint16, [C.c_uint16], [100]),
    ('xms_move', C.c_uint16, [], []),
    ('xms_release', C.c_uint16, [C.c_uint16], [1]),
    ('xms_hma_request', C.c_uint16, [], []),
    ('xms_hma_release', C.c_uint16, [], []),
    ('xms_a20_global_enable', C.c_uint16, [], []),
    ('xms_a20_global_disable', C.c_uint16, [], []),
    ('xms_a20_local_enable', C.c_uint16, [], []),
    ('xms_a20_local_disable', C.c_uint16, [], []),
    ('xms_a20_query', C.c_uint16, [], []),
    ('xms_lock', C.c_uint32, [C.c_uint16], [1]),
    ('xms_unlock', C.c_uint16, [C.c_uint16], [1]),
    ('xms_handle_info', C.c_uint16, [C.c_uint16], [1]),
    ('xms_resize', C.c_uint16, [C.c_uint16, C.c_uint16], [4, 1]),
    ('xms_umb_request', C.c_uint16, [C.c_uint16], [64]),
    ('xms_umb_release', C.c_uint16, [C.c_uint16], [0xd000]),
]
WRITTEN = [('xms_entry', 4), ('xms_umb_address', 2), ('xms_umb_paragraphs', 2),
           ('pool_handle_info', 4)]


def check_driver(lib, name, result, argtypes, args):
    m = Machine()
    reports = []

    def multiplex(m):
        same('multiplex function', m.reg('ax'), 0x4300)
        m.set_reg('ax', 0x4300)     # AL is not 80h: no driver

    def refuse(m):
        m.set_reg('ax', 0)
        m.set_reg('bx', 0x0080)     # BL = 80h, not implemented
        m.set_reg('dx', 0)

    def report(m):
        reports.append(m.word(m.reg('ss'), m.reg('sp') + 4))

    m.on_int = {0x2f: multiplex, 0x61: refuse, 0x62: report}
    patch(m, '_pool_error_report', 0x62)
    before = {}
    for symbol, size in WRITTEN:
        data = bytes(range(0x11, 0x11 + size))
        m.write(*m.symbol('_' + symbol), data)
        C.memmove((C.c_uint8 * size).in_dll(lib, symbol), data, size)
    if name != 'xms_driver_find':
        entry = struct.pack('<HH', 0, stub(m, 0x61))
        m.write(*m.symbol('_xms_entry'), entry)
        C.memmove((C.c_uint8 * 4).in_dll(lib, 'xms_entry'), entry, 4)
        before['xms_entry'] = entry
    for counter in ('stub_reports', 'stub_error'):
        C.c_int.in_dll(lib, counter).value = 0
    dgroup = m.read(m.dgroup, 0, 0x10000)
    ax, dx = m.call('_' + name, *args)
    after = m.read(m.dgroup, 0, 0x10000)
    function = getattr(lib, name)
    function.restype, function.argtypes = result, argtypes
    got = function(*args)
    if name == 'xms_driver_find':
        same(name, (ax, dx), (0, 0))
        same(name, got or 0, 0)
    else:
        same(name, ax, got & 0xffff)    # of xms_lock DX is what the report left
    same(name + ' reports', (len(reports), reports[-1] if reports else 0),
         (C.c_int.in_dll(lib, 'stub_reports').value, C.c_int.in_dll(lib, 'stub_error').value))
    allowed = set()
    for symbol, size in WRITTEN:
        off = m.symbol('_' + symbol)[1]
        allowed.update(range(off, off + size))
        same(name + ' ' + symbol, after[off:off + size],
             bytes((C.c_uint8 * size).in_dll(lib, symbol)))
    stray = [i for i in range(0x10000) if dgroup[i] != after[i] and i not in allowed]
    same(name + ' other bytes of DGROUP written', stray[:4], [])


def check_services(lib):
    check_driver(lib, 'xms_driver_find', C.c_void_p, [], [])
    print('%-24s %5d case, identical' % ('xms_driver_find', 1))
    for service in SERVICES:
        check_driver(lib, *service)
    print('%-24s %5d cases, identical' % ('xms, driver refusing', len(SERVICES)))


# ---- 2. the pool ------------------------------------------------------------

class Dos:
    """The original pool, over an XMS driver with `kilobytes` free."""

    def __init__(self, kilobytes, preload):
        m = self.m = Machine()
        self.kilobytes, self.preload, self.memory = kilobytes, preload, bytearray()
        driver = stub(m, 0x61)

        def multiplex(m):
            if m.reg('ax') == 0x4300:
                m.set_reg('ax', 0x4380)
            else:
                m.set_reg('bx', 0)
                m.set_reg('es', driver)

        def service(m):
            function = m.reg('ax') >> 8
            if function == 8:
                m.set_reg('ax', self.kilobytes)
                m.set_reg('dx', self.kilobytes)
                m.set_reg('bx', 0)
            elif function == 9:
                same('allocation fits', m.reg('dx') <= self.kilobytes, True)
                self.memory = bytearray(m.reg('dx') * 1024)
                m.set_reg('ax', 1)
                m.set_reg('dx', 1)
            elif function == 0x0a:
                m.set_reg('ax', 1)
            elif function == 0x0b:
                size, sh, so, dh, do = struct.unpack(
                    '<IHIHI', m.read(m.reg('ds'), m.reg('si'), 16))
                same('move size even', size & 1, 0)
                data = (self.memory[so:so + size] if sh else
                        m.read(so >> 16, so & 0xffff, size))
                same('move inside the block', len(data), size)
                if dh:
                    same('move inside the block', do + size <= len(self.memory), True)
                    self.memory[do:do + size] = data
                else:
                    m.write(do >> 16, do & 0xffff, data)
                m.set_reg('ax', 1)
            else:
                raise Differs('XMS function %02Xh' % function)

        def preload_size(m):
            limit = m.word(m.reg('ss'), m.reg('sp') + 4) | m.word(
                m.reg('ss'), m.reg('sp') + 6) << 16
            value = min(self.preload, limit)
            m.set_reg('ax', value & 0xffff)
            m.set_reg('dx', value >> 16)

        m.on_int = {0x2f: multiplex, 0x61: service, 0x63: preload_size}
        patch(m, '_file_preload_size', 0x63)

    def call(self, name, *words):
        ax, dx = self.m.call('_' + name, *words)
        return ax | dx << 16

    def pools(self):
        data = self.m.read(*self.m.symbol('_pools'), 28)
        return [struct.unpack_from('<HIII', data, i * 14) for i in range(2)]


class Host:
    def __init__(self, lib, kilobytes, preload):
        self.lib = lib
        C.c_uint16.in_dll(lib, 'dos_pool_kilobytes').value = kilobytes
        C.c_uint32.in_dll(lib, 'stub_preload').value = preload
        C.c_uint32.in_dll(lib, 'xms_entry').value = 0
        for name, result, args in (
                ('pool_detect', C.c_uint32, []),
                ('pool_initialize', C.c_int16, [C.c_uint32]),
                ('pool_allocate', C.c_void_p, [C.c_uint32, C.c_int16]),
                ('pool_release', None, [C.c_void_p]),
                ('pool_shutdown', None, []),
                ('pool_contains', C.c_int16, [C.c_void_p]),
                ('pool_block_size', C.c_uint32, [C.c_void_p]),
                ('pool_largest_free', C.c_uint32, [C.c_int16]),
                ('pool_total_free', C.c_uint32, [C.c_int16])):
            getattr(lib, name).restype, getattr(lib, name).argtypes = result, args

    def base(self):
        return C.c_void_p.in_dll(self.lib, 'dos_pool_memory').value or 0


def compare_headers(dos, host, what):
    """Walk both parts. `previous` of a block in use is not set by the
    original (it is what lay on the stack)."""
    for index, (_handle, base, size, _head) in enumerate(dos.pools()):
        position, steps = base, 0
        while position < base + size:
            a = list(struct.unpack_from('<4I', dos.memory, position))
            b = list(struct.unpack('<4I', C.string_at(host.base() + position, 16)))
            if a[2] == NONE:
                a[3] = b[3] = 0
            same('%s: header at %x of part %d' % (what, position, index), a, b)
            position += a[0] + 16
            steps += 1
            same(what + ': the walk ends', steps < 10000, True)


def pool_run(lib, seed, kilobytes, requested, preload, steps):
    rng = random.Random(seed)
    dos, host = Dos(kilobytes, preload), Host(lib, kilobytes, preload)
    same('detect', dos.call('pool_detect'), lib.pool_detect())
    result = dos.call('pool_initialize', requested & 0xffff, requested >> 16) & 0xffff
    same('initialize', result, lib.pool_initialize(requested))
    compare_headers(dos, host, 'initialize')
    base = dos.pools()
    live, count = [], 0

    def token(address, index):
        """The original's pool pointer for an address of the block."""
        value = address - base[index][1] | (0xf0 | index) << 24
        return value & 0xffff, value >> 16

    # The boundary of first fit: a rest of 64 bytes is not split off.
    for rest in (0, 16, 48, 64, 80, 96):
        size = lib.pool_largest_free(0) - rest
        if size <= 0 or size > 0x7fffffff:
            continue
        value = dos.call('pool_allocate', size & 0xffff, size >> 16, 0)
        pointer = lib.pool_allocate(size, 0)
        same('rest %d' % rest, base[0][1] + (value & 0xffffff), (pointer or 0) - host.base())
        compare_headers(dos, host, 'rest %d' % rest)
        dos.call('pool_release', value & 0xffff, value >> 16)
        lib.pool_release(pointer)
        compare_headers(dos, host, 'rest %d released' % rest)
        count += 2

    for step in range(steps):
        what = 'run %s step %d' % (seed, step)
        choice = rng.random()
        if choice < 0.55 or not live:
            index = rng.choice([0, 0, 0, 1])
            size = rng.choice([0, 1, 16, 17, 64, 65, rng.randrange(1, 200),
                               rng.randrange(1, 3000), rng.randrange(1, 40000)])
            value = dos.call('pool_allocate', size & 0xffff, size >> 16, index)
            pointer = lib.pool_allocate(size, index)
            if not value:
                same(what + ' allocate %d' % size, pointer, None)
            else:
                same(what + ' part', value >> 24, 0xf0 | index)
                address = base[index][1] + (value & 0xffffff)
                same(what + ' allocate %d' % size, address,
                     (pointer or 0) - host.base())
                live.append((address, index))
        elif choice < 0.95:
            address, index = live.pop(rng.randrange(len(live)))
            dos.call('pool_release', *token(address, index))
            lib.pool_release(host.base() + address)
            # A second release, while the header still says "free".
            if struct.unpack_from('<I', dos.memory, address - 8)[0] != NONE:
                dos.call('pool_release', *token(address, index))
                lib.pool_release(host.base() + address)
        else:
            outside = (C.c_uint8 * 4)()
            dos.call('pool_release', 0x10, 0x5000)
            lib.pool_release(C.addressof(outside))
            dos.call('pool_release', 0, 0)
            lib.pool_release(None)
            same(what + ' contains, outside', dos.call('pool_contains', 0x10, 0x5000) & 0xffff,
                 lib.pool_contains(C.addressof(outside)))
        for address, index in rng.sample(live, min(3, len(live))):
            words = token(address, index)
            same(what + ' contains', dos.call('pool_contains', *words) & 0xffff,
                 lib.pool_contains(host.base() + address))
            same(what + ' block size', dos.call('pool_block_size', *words),
                 lib.pool_block_size(host.base() + address))
        for index in (0, 1):
            same(what + ' largest', dos.call('pool_largest_free', index),
                 lib.pool_largest_free(index))
            same(what + ' total', dos.call('pool_total_free', index),
                 lib.pool_total_free(index))
        compare_headers(dos, host, what)
        count += 1
    for address, index in live:
        dos.call('pool_release', *token(address, index))
        lib.pool_release(host.base() + address)
        compare_headers(dos, host, 'release all')
    dos.call('pool_shutdown')
    lib.pool_shutdown()
    same('after shutdown', dos.call('pool_allocate', 16, 0, 0), lib.pool_allocate(16, 0) or 0)
    return count


RUNS = [  # seed, KB free, requested, bytes to preload, steps
    (1, 4096, 910000, 300000, 600),
    (2, 64, 30000, 10000, 600),
    (3, 16, 910000, 5000, 200),     # the request is larger than the memory
    (4, 40, 0, 20000, 300),         # as startup without extended memory
    (5, 200, 100000, 0, 500),
]


def check_pool(lib):
    total = 0
    for run in RUNS:
        total += pool_run(lib, *run)
    print('%-24s %5d operations in %d pools, identical' % ('host pool', total, len(RUNS)))
    # No XMS at all.
    host = Host(lib, 0, 0)
    same('no XMS', (lib.pool_detect(), lib.pool_initialize(1000), lib.pool_allocate(16, 0)),
         (0, 0, None))
    print('%-24s %5d case, as a machine without XMS' % ('dos_pool_kilobytes = 0', 1))
    del host


def main():
    failed = False
    with tempfile.TemporaryDirectory() as directory:
        for check, lib, spoiled, switch in (
                (check_services, build(directory, 'xms.so', NO_POOL_STUBS),
                 build(directory, 'xms_broken.so', NO_POOL_STUBS, '-DXMS_BREAK'), '-DXMS_BREAK'),
                (check_pool, build(directory, 'pool.so', POOL_STUBS, '-DDOS_HOST_POOL'),
                 build(directory, 'pool_broken.so', POOL_STUBS, '-DDOS_HOST_POOL',
                       '-DPOOL_BREAK'), '-DPOOL_BREAK')):
            try:
                check(lib)
            except Differs as error:
                failed = True
                print('%s FAILED: %s' % (check.__name__, error))
            try:
                check(spoiled)
                failed = True
                print('rejection: %s was accepted' % switch)
            except Differs as error:
                print('rejection: %s rejected (%s)' % (switch, str(error)[:70]))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
