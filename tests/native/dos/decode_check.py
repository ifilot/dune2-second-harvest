#!/usr/bin/env python3
"""resource_decode4 and resource_decode3 of src/native/dos against the
original routines under the 8086 emulator.

  python3 tests/native/dos/decode_check.py

The build helpers here are also used by the other checks of the package."""
import ctypes
import os
import random
import struct
import subprocess
import sys
from ctypes import c_int16, c_uint16, c_uint32, c_void_p
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
import dune2_asset_export as assets  # noqa: E402
from dune2_port_emu import Machine  # noqa: E402

OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/port-codec'))
NATIVE = ROOT / 'src/native/dos'
STUBS = Path(__file__).with_name('decode_stubs.c')      # dos_memory, dos_mk_fp
SRC, DST = 0xa000, 0xb000       # emulator segments of the test buffers


def build(name, sources, defines=()):
    OUT.mkdir(parents=True, exist_ok=True)
    out = OUT / (name + '.so')
    subprocess.run(['gcc', '-shared', '-fPIC', '-std=c17', '-fsigned-char', '-O1', '-Wall', '-Wextra',
                    '-Werror', *['-D' + d for d in defines], *[str(s) for s in sources],
                    '-o', str(out)], check=True)
    return ctypes.CDLL(str(out))


def members(extension):
    """(archive/name, bytes) of every PAK member with that extension."""
    for pak in sorted((ROOT / 'binaries/game-v1.0').glob('*.PAK')):
        for name, _offset, body in assets.parse_pak(pak.read_bytes()):
            if name.endswith('.' + extension):
                yield pak.name + '/' + name, body


def differ(label, got, want):
    if got != want:
        at = next((i for i, (a, b) in enumerate(zip(got, want)) if a != b), min(len(got), len(want)))
        raise AssertionError('%s: differs at %X: C %s, original %s' % (
            label, at, got[at:at + 8].hex(), want[at:at + 8].hex()))


class Decode:
    def __init__(self, lib):
        self.m = Machine()
        self.lib = lib
        lib.resource_decode4.restype = c_uint16
        lib.resource_decode4.argtypes = (c_void_p, c_void_p, c_uint16)
        lib.resource_decode3.restype = c_uint16
        lib.resource_decode3.argtypes = (c_uint16, c_uint16)
        # The library's dos_memory stands for the emulator's: the same
        # segments, so the same pointers.
        base = ctypes.addressof((ctypes.c_char * 0x110000).in_dll(lib, 'dos_memory'))
        self.src = (ctypes.c_char * 0x10000).from_address(base + SRC * 16)
        self.dst = (ctypes.c_char * 0x60000).from_address(base + DST * 16)

    def four(self, label, stream, limit, fill, source_at=0, target_at=0):
        """One call; fill is the content of the target beforehand."""
        m = self.m
        source = bytes(source_at) + stream
        source += bytes(0x10000 - len(source))
        ctypes.memmove(self.src, source, len(source))
        ctypes.memmove(self.dst, fill, len(fill))
        m.write(SRC, 0, source)
        m.write(DST, 0, fill)
        got = self.lib.resource_decode4(ctypes.addressof(self.src) + source_at,
                                        ctypes.addressof(self.dst) + target_at, limit)
        want = m.call('_resource_decode4', source_at, SRC, target_at, DST, limit)[0]
        assert got == want, (label, 'result', got, want)
        differ(label, self.dst.raw[:len(fill)], m.read(DST, 0, len(fill)))
        differ(label + ' source', self.src.raw[:0x10000], m.read(SRC, 0, 0x10000))
        return got

    def overlap(self, label, memory, source_at, target_at, limit):
        """Source and target in one segment."""
        m = self.m
        ctypes.memmove(self.dst, memory, len(memory))
        m.write(DST, 0, memory)
        base = ctypes.addressof(self.dst)
        got = self.lib.resource_decode4(base + source_at, base + target_at, limit)
        want = m.call('_resource_decode4', source_at, DST, target_at, DST, limit)[0]
        assert got == want, (label, 'result', got, want)
        differ(label, self.dst.raw[:len(memory)], m.read(DST, 0, len(memory)))

    def three(self, label, stream, extent):
        m = self.m
        source = stream + bytes(0x10000 - len(stream))
        fill = bytes([0x5a]) * extent
        ctypes.memmove(self.src, source, len(source))
        ctypes.memmove(self.dst, fill, extent)
        m.write(SRC, 0, source)
        m.write(DST, 0, fill)
        got = self.lib.resource_decode3(SRC, DST)
        want = m.call('_resource_decode3', SRC, DST)[0]
        assert got == want, (label, 'result', got, want)
        differ(label, self.dst.raw[:extent], m.read(DST, 0, extent))


def valid_stream(rng, size):
    """A well formed format 4 stream of about size output bytes."""
    out, n = bytearray(), 0
    while n < size:
        kind = rng.choice(('back', 'literal', 'position', 'fill', 'long') if n else ('literal', 'fill'))
        if kind == 'back':
            count, back = rng.randint(3, 10), rng.randint(1, min(n, 4095))
            out += bytes(((count - 3) << 4 | back >> 8, back & 0xff))
        elif kind == 'literal':
            count = rng.randint(1, 63)
            out += bytes((0x80 | count,)) + rng.randbytes(count)
        elif kind == 'position':
            count = rng.randint(3, 0x3d + 2)
            out += bytes((0xc0 | (count - 3),)) + struct.pack('<H', rng.randrange(n))
        elif kind == 'fill':
            count = rng.randint(0, 600)
            out += struct.pack('<BHB', 0xfe, count, rng.randrange(256))
        else:
            count = rng.randint(0, 600)
            out += struct.pack('<BHH', 0xff, count, rng.randrange(n))
        n += count
    return bytes(out) + b'\x80', n


def runs_stream(rng, sizes):
    """A format 3 stream with runs of the given (kind, count)."""
    body, total = bytearray(), 0
    for kind, count in sizes:
        if kind == 'literal':
            body += bytes((count,)) + rng.randbytes(count)
        elif kind == 'short':
            body += bytes((0x100 - count, rng.randrange(256)))
        else:
            body += struct.pack('>BHB', 0, count, rng.randrange(256))
        total += count
    skipped = rng.randbytes(rng.choice((0, 0, 1, 7, 300)))
    head = struct.pack('<HIH', rng.randrange(0x10000), total, len(skipped)) + skipped
    return head + bytes(body), total


def check(lib, quick=False):
    d = Decode(lib)
    rng = random.Random(0x40)
    fill = rng.randbytes(0xf000) + bytes(0x1000)
    counts = {}

    def count(key):
        counts[key] = counts.get(key, 0) + 1

    # Real data: the pictures, the frames of the animations, packed sprites.
    for name, body in members('CPS'):
        _size, method, length, palette = struct.unpack_from('<HHIH', body)
        assert method == 4, (name, method)
        written = d.four(name, body[10 + palette:], 0xffff, fill)
        assert written == length, (name, written, length)
        count('CPS')
        if quick:
            break
    for name, body in members('WSA'):
        frames = struct.unpack_from('<H', body)[0]
        offsets = struct.unpack_from('<%dI' % (frames + 2), body, 8)
        for i in range(frames + 1):
            if offsets[i] and offsets[i + 1]:
                d.four('%s frame %d' % (name, i), body[offsets[i]:offsets[i + 1]], 0xffff, fill)
                count('WSA frames')
        if quick:
            break
    for name, body in members('SHP'):
        number = struct.unpack_from('<H', body)[0]
        for i, at in enumerate(struct.unpack_from('<%dH' % number, body, 2)):
            if not at:
                continue
            flags, _h, _w, _h2, size, unpacked = struct.unpack_from('<HBHBHH', body, at)
            if not flags & 2:
                start = at + 10 + (16 if flags & 1 else 0)
                d.four('%s %d' % (name, i), body[start:at + size], unpacked, fill)
                count('SHP frames')
        if quick:
            break

    # Well formed random streams, cut by limits, at unaligned places.
    for i in range(20 if quick else 600):
        stream, size = valid_stream(rng, rng.choice((1, 20, 300, 3000, 20000)))
        limit = rng.choice((0, 1, 2, size, max(size - 1, 0), size + 1, 0xffff, rng.randint(0, size + 5)))
        d.four('valid %d' % i, stream, min(limit, 0xc000), fill,
               source_at=rng.randrange(64), target_at=rng.randrange(64))
        count('valid streams')
    # Random bytes. The last 4 KiB of the target are zero and never
    # written, so a reference before the start reads 0 on both sides.
    for i in range(20 if quick else 2000):
        stream = bytearray(rng.randbytes(rng.randint(1, 2000)))
        if rng.random() < 0.3:
            stream[0] = rng.choice((0x80, 0, 0x7f, 0xfe, 0xff, 0xc0, 0xbf, 0x81))
        d.four('random %d' % i, bytes(stream) + b'\x80' * 8, rng.randint(0, 0xc000), fill)
        count('random streams')
    for name, stream, limit in (('limit 0', b'\x81A\x80', 0), ('distance 0', b'\x00\x00\x80', 100),
                                ('long copy of 0', b'\xff\0\0\0\0\x80', 100),
                                ('fill of FFFF', b'\xfe\xff\xffZ\x80', 0xc000),
                                ('repeat by distance 1', b'\x81Q\x70\x01\x80', 100)):
        d.four(name, stream, limit, fill)
        count('boundary')
    # Source and target in one segment, the stream also written over. A
    # reference that leaves the segment downwards reads the next 64 KiB,
    # which are zero.
    d.m.write(0xc000, 0, bytes(0x10000))
    for i in range(20 if quick else 800):
        stream, size = valid_stream(rng, rng.choice((20, 300, 3000)))
        memory = bytearray(rng.randbytes(0x6000)) + bytes(0xa000)
        target_at = rng.randrange(0x1000, 0x1200)
        source_at = target_at - rng.choice((-200, -17, -3, -1, 1, 2, 17, 200, -len(stream), -size,
                                            rng.randint(-40, 40)))
        source_at = max(source_at, 0)
        memory[source_at:source_at + len(stream)] = stream
        d.overlap('overlap %d' % i, bytes(memory), source_at, target_at, min(size + 100, 0x4000))
        count('overlapping')
    four = dict(counts)

    # Format 3, random streams only: the CPS files all use format 4.
    for i in range(10 if quick else 400):
        sizes = []
        for _ in range(rng.randint(1, 60)):
            kind = rng.choice(('literal', 'short', 'long'))
            sizes.append((kind, {'literal': rng.randint(1, 127), 'short': rng.randint(1, 128),
                                 'long': rng.choice((0, 1, 255, 256, 700))}[kind]))
        stream, total = runs_stream(rng, sizes)
        d.three('runs %d' % i, stream, total + 64)
        count('runs streams')
    # Past 64 KiB of output, and runs that wrap inside their segment.
    for i, sizes in enumerate(([('long', 0xffff)] * 3,
                               [('literal', 15), ('long', 0xffff), ('literal', 127), ('short', 128)],
                               [('short', 7), ('long', 0xfff9), ('long', 0xffff), ('literal', 3)],
                               [('long', 0), ('short', 1)])):
        stream, total = runs_stream(rng, sizes)
        d.three('long runs %d' % i, stream, total + 0x10010)
        count('runs streams')
    return four, counts['runs streams']


def main():
    source = NATIVE / 'engine/files/decode.c'
    four, three = check(build('decode', [source, STUBS]))
    print('resource_decode4: %d cases equal (%s)' % (
        sum(four.values()), ', '.join('%d %s' % (v, k) for k, v in four.items())))
    print('resource_decode3: %d cases equal' % three)
    try:
        check(build('decode_mutant', [source, STUBS], ['DECODE_SHORTEST_COPY=2']), quick=True)
    except AssertionError:
        print('rejection: shortest copy of 2 is detected')
    else:
        sys.exit('rejection check FAILED: the mutant was accepted')


if __name__ == '__main__':
    main()
