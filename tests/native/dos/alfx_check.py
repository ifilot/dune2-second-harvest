#!/usr/bin/env python3
"""The FM driver of the game, ALFX.DRV, under the interpreter of
src/native/sound/alfx.c and under unicorn, an emulator of the processor.

  instructions  each instruction of the driver from 24 random states:
                registers, flags, memory and writes to the chip are the same.
                The overflow flag is not compared after a shift by CL, where
                the processor leaves it undefined.
  tracks        the 38 tracks of the 21 ADL banks: 700 ticks give the same
                writes in the same ticks as under unicorn, and 12000 ticks
                the hashes that the driver gave under unicorn once.

Rejected must be six interpreters with one other line, an instruction that the
driver does not have, and a driver with one other byte. The random sessions
and every sequence of each bank, through the whole of the sound code, are in
sounddrv_check.py. Ends with 77 without the game (DUNE2_GAME, else
binaries/game-v1.0), unicorn or capstone."""
import ctypes as C
import hashlib
import os
import random
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[3]
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(ROOT / 'tools')]
GAME = Path(os.environ.get('DUNE2_GAME') or ROOT / 'binaries/game-v1.0')
if not (GAME / 'SOUND.PAK').is_file():
    print('NOT RUN: no game files in %s' % GAME)
    sys.exit(77)
try:
    import unicorn as uc
    from capstone import CS_ARCH_X86, CS_MODE_16, Cs
    from unicorn import x86_const as x86
except ImportError as error:
    print('NOT RUN: %s' % error)
    sys.exit(77)
from dune2_native_assets import formats  # noqa: E402

DRIVER = 'cafe6488b4d31da6064b6f9c386dd98e9015d81e1a31555e4d0edee028a0af3b'
SIZE, CODE = 6517, 0x6bd
SPANS = ((CODE, 0x18af), (0x18d3, 0x18df))       # the rest is data and two tables of addresses
IMAGE, BANK, STACK = 0x1000, 0x2000, 0x3000
BANK_SIZE, STACK_AT = 16384, 0xfe00
STATES, TICKS, LONG = 24, 700, 12000
LONG_SHA256 = '54ae33f9cdc48302d8c42131d7e10671e9e8a731e988deb3d0d20ae01627e611'
FILES = {name: data for name, _, data in formats.parse_pak((GAME / 'SOUND.PAK').read_bytes())}
IMAGE_BYTES = FILES['ALFX.DRV']
R = [getattr(x86, 'UC_X86_REG_' + n) for n in 'AX CX DX BX SP BP SI DI ES CS SS DS IP'.split()]
FLAG_BITS = (0, 6, 7, 11)                         # CF ZF SF OF
OUT_OPS, SHIFT_CL, STOS = (0xee,), (0xd2, 0xd3), 0xf2


class Alfx(C.Structure):
    _fields_ = [('image', C.c_uint8 * SIZE), ('bank', C.c_uint8 * BANK_SIZE), ('stack', C.c_uint8 * 256),
                ('bank_length', C.c_int), ('failed', C.c_bool), ('latch', C.c_uint8), ('write', C.c_void_p),
                ('context', C.c_void_p)]


def build(folder, name, change=None):
    """The interpreter as a library, with one place of alfx.c changed."""
    base = Path(folder) / name
    (base / 'sound').mkdir(parents=True)
    text = (ROOT / 'src/native/sound/alfx.c').read_text()
    if change:
        assert text.count(change[0]) == 1, change
        text = text.replace(*change)
    (base / 'sound/alfx.c').write_text(text)
    (base / 'sound/alfx.h').write_text((ROOT / 'src/native/sound/alfx.h').read_text())
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c17', '-O2', '-shared', '-fPIC', '-I' + str(base),
                    str(HERE / 'alfx_step.c'), '-o', str(base / 'alfx.so')], check=True)
    return base / 'alfx.so'


def load(path):
    library = C.CDLL(str(path))
    library.track.restype = C.c_uint32
    assert library.size_of_alfx() == C.sizeof(Alfx)
    return library


class Original:
    """The driver under unicorn."""

    def __init__(self):
        self.cpu = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_16)
        self.cpu.mem_map(0, 0x110000)
        self.cpu.mem_write(IMAGE << 4, IMAGE_BYTES)
        self.latch, self.pairs = 0, []
        self.cpu.hook_add(uc.UC_HOOK_INSN, self.out, None, 1, 0, x86.UC_X86_INS_OUT)
        self.cpu.hook_add(uc.UC_HOOK_INSN, lambda *_: 0, None, 1, 0, x86.UC_X86_INS_IN)

    def out(self, cpu, port, size, value, _):
        assert size == 1 and port in (0x388, 0x389), hex(port)
        if port == 0x388:
            self.latch = value
        else:
            self.pairs.append((self.latch, value))

    def set(self, registers):
        for reg, value in zip(R, registers):
            self.cpu.reg_write(reg, value)

    def call(self, command=None, ax=0, dx=0):
        frame = struct.pack('<HH', 0xffff, IMAGE) + (b'' if command is None else b'\2\0')
        sp = 0xff00 - len(frame)
        self.cpu.mem_write((STACK << 4) + sp, frame)
        at = 3 if command is None else 0
        self.set([ax, 0, dx, command or 0, sp, 0, 0, 0, IMAGE, IMAGE, STACK, IMAGE, at])
        self.cpu.emu_start((IMAGE << 4) + at, (IMAGE << 4) + 0xffff, count=500000)
        assert self.cpu.reg_read(x86.UC_X86_REG_IP) == 0xffff and self.cpu.reg_read(x86.UC_X86_REG_SP) == 0xff00


def instructions():
    decoder = Cs(CS_ARCH_X86, CS_MODE_16)
    out = []
    for start, end in SPANS:
        block = list(decoder.disasm(IMAGE_BYTES[start:end], start))
        assert sum(i.size for i in block) == end - start
        out += [(i.address, i.size, i.mnemonic + ' ' + i.op_str) for i in block]
    return out


def steps(path, places, seed):
    """(states compared, the first difference or None)"""
    library, original, rnd = load(path), Original(), random.Random(seed)
    cpu, d, compared = original.cpu, Alfx(), 0
    C.memmove(d.image, IMAGE_BYTES, SIZE)
    d.bank_length = BANK_SIZE
    out, count = (C.c_uint8 * 64)(), C.c_int()
    small = (0, 1, 2, 0x7f, 0x80, 0xff, 0x100, 0x7fff, 0x8000, 0xffff)
    for at, size, name in places:
        code, here, tries = IMAGE_BYTES[at:at + size], 0, 0
        code = code[1:] if code[0] == 0x2e else code
        while here < STATES:
            tries += 1
            if tries > 40 * STATES:
                return compared, '%04x %s: every state fails' % (at, name)
            def value():
                return rnd.choice(small) if rnd.random() < .3 else rnd.getrandbits(16)
            def pointer():
                return rnd.randrange(0x500) if rnd.random() < .8 else value()
            cx = rnd.randrange(8) if code[0] in SHIFT_CL else rnd.randrange(60) if code[0] == STOS else value()
            state = [value(), cx, rnd.choice((0x388, 0x389)) if code[0] in OUT_OPS else value(), pointer(),
                     rnd.randrange(0xfe10, 0xfef0, 2),
                     rnd.randrange(0xfe00, 0xfef0) if rnd.random() < .5 else pointer(), pointer(), pointer(),
                     rnd.choice((IMAGE, BANK)), IMAGE, STACK, rnd.choice((IMAGE, BANK)), at, rnd.getrandbits(4)]
            data, bank, stack = rnd.randbytes(CODE), rnd.randbytes(BANK_SIZE), rnd.randbytes(256)
            C.memmove(d.image, data, CODE)
            C.memmove(d.bank, bank, BANK_SIZE)
            C.memmove(d.stack, stack, 256)
            d.latch = original.latch = rnd.getrandbits(8)
            mine = (C.c_uint16 * 14)(*state)
            result = library.one_step(C.byref(d), mine, out, C.byref(count))
            if result < 0:
                return compared, '%04x %s: not known' % (at, name)
            if result:
                continue                          # outside the three segments
            original.pairs = []
            cpu.mem_write(IMAGE << 4, data)
            cpu.mem_write(BANK << 4, bank)
            cpu.mem_write((STACK << 4) + STACK_AT, stack)
            original.set(state)
            cpu.reg_write(x86.UC_X86_REG_EFLAGS, 2 | sum((state[13] >> i & 1) << b for i, b in enumerate(FLAG_BITS)))
            if code[0] == STOS:
                cpu.emu_start((IMAGE << 4) + at, (IMAGE << 4) + at + size)
            else:
                cpu.emu_start((IMAGE << 4) + at, 0, count=1)
            flags = cpu.reg_read(x86.UC_X86_REG_EFLAGS)
            theirs = [cpu.reg_read(r) for r in R] + [sum((flags >> b & 1) << i for i, b in enumerate(FLAG_BITS))]
            mine = list(mine)
            if code[0] in SHIFT_CL:
                mine[13] &= 7
                theirs[13] &= 7
            pairs = [(out[2 * i], out[2 * i + 1]) for i in range(count.value)]
            same = (mine == theirs and pairs == original.pairs and d.latch == original.latch
                    and bytes(d.image) == bytes(cpu.mem_read(IMAGE << 4, SIZE))
                    and bytes(d.bank) == bytes(cpu.mem_read(BANK << 4, BANK_SIZE))
                    and bytes(d.stack) == bytes(cpu.mem_read((STACK << 4) + STACK_AT, 256)))
            if not same:
                return compared, '%04x %s\n  from %s\n  here %s\n  DOS  %s' % (
                    at, name, *(' '.join('%04x' % v for v in x) for x in (state, mine, theirs)))
            here += 1
            compared += 1
    return compared, None


def tracks():
    """(bank, track, sequence): music is on channel 9."""
    out = []
    for n in range(21):
        raw = FILES['DUNE%d.ADL' % n]
        for t in range(2, 9):
            at = 120 + 2 * raw[t]
            if raw[t] != 255 and raw[120 + struct.unpack_from('<H', raw, at)[0]:][:1] == b'\t':
                out.append((n, t, raw[t]))
    return out


def hashed(library, image, n, sequence, ticks):
    d, count = Alfx(), C.c_uint()
    bank = FILES['DUNE%d.ADL' % n][120:][:BANK_SIZE]
    C.memmove(d.image, image, SIZE)
    C.memmove(d.bank, bank, len(bank))
    return library.track(C.byref(d), sequence, ticks, C.byref(count)), count.value


def track(path, n, t, sequence):
    """(the line of 12000 ticks, the first difference or None)"""
    original, digest, count = Original(), 2166136261, 0
    original.cpu.mem_write(BANK << 4, FILES['DUNE%d.ADL' % n][120:])
    original.call(2)
    original.call(4, dx=BANK)
    original.call(6, ax=sequence)
    for i in range(TICKS + 1):
        for pair in original.pairs:
            for byte in pair:
                digest = ((digest ^ byte) * 16777619) & 0xffffffff
        count += len(original.pairs)
        original.pairs = []
        if i < TICKS:
            original.call()
            for pair in original.pairs:
                for byte in pair:
                    digest = ((digest ^ byte) * 16777619) & 0xffffffff
            digest = ((digest ^ 256) * 16777619) & 0xffffffff
            count += len(original.pairs)
            original.pairs = []
    library = load(path)
    here = hashed(library, IMAGE_BYTES, n, sequence, TICKS)
    long = hashed(library, IMAGE_BYTES, n, sequence, LONG)
    return ('%d %d %d %08x' % (n, t, long[1], long[0]),
            None if here == (digest, count) else 'DUNE%d.ADL track %d: %s, DOS %s' % (n, t, here, (digest, count)))


CHANGES = {
    'condition': ('is = f->zero || f->sign != f->overflow', 'is = f->sign != f->overflow'),
    'CALL': ('push(c, c->ip);\n        c->ip += to;', 'push(c, c->ip - 1);\n        c->ip += to;'),
    'stack segment': ('stack ? SS : DS', 'DS'),
    'high registers': ('hi(c->r[p.number - 4])', 'lo(c->r[p.number - 4])'),
    'LOOP': ('if (--r[CX])', 'if (r[CX]--)'),
    'far return': ('c->segment[CS] = pop(c);', '(void)0;'),
}


def main():
    assert hashlib.sha256(IMAGE_BYTES).hexdigest() == DRIVER, 'ALFX.DRV is not that of v1.0'
    places, music = instructions(), tracks()
    parts = [places[i::16] for i in range(16)]
    with tempfile.TemporaryDirectory(prefix='alfx-') as folder, \
            ProcessPoolExecutor(min(8, os.cpu_count() or 1)) as pool:
        good = build(folder, 'good')
        wrong = {name: build(folder, 'wrong%d' % i, change) for i, (name, change) in enumerate(CHANGES.items())}
        a = [pool.submit(steps, good, part, i) for i, part in enumerate(parts)]
        b = [pool.submit(track, good, *m) for m in music]
        c = {name: [pool.submit(steps, path, part, i) for i, part in enumerate(parts)] for name, path in wrong.items()}
        for job in a + b:
            if job.result()[1]:
                sys.exit('FAIL: ' + job.result()[1])
        lines = ''.join(job.result()[0] + '\n' for job in b)
        if hashlib.sha256(lines.encode()).hexdigest() != LONG_SHA256:
            sys.exit('FAIL: other hashes over %d ticks\n%s' % (LONG, lines))
        for name, jobs in c.items():
            if not any(job.result()[1] for job in jobs):
                sys.exit('FAIL: a wrong interpreter is not seen: ' + name)
        library = load(good)
        d, out, count = Alfx(), (C.c_uint8 * 64)(), C.c_int()
        C.memmove(d.image, IMAGE_BYTES, SIZE)
        d.image[CODE] = 0xf4                      # HLT
        if library.one_step(C.byref(d), (C.c_uint16 * 14)(*[0] * 12, CODE, 0), out, C.byref(count)) != -1:
            sys.exit('FAIL: an instruction that the driver does not have is taken')
        n, _, sequence = music[0]
        other = bytearray(IMAGE_BYTES)
        other[0xb4e] = 0xc3                         # RET as the first instruction of a tick
        if hashed(library, bytes(other), n, sequence, TICKS) == hashed(library, IMAGE_BYTES, n, sequence, TICKS):
            sys.exit('FAIL: the bytes of the driver are not what runs')
        print('PASS: %d instructions of ALFX.DRV from %d states, %d tracks; %d wrong ones rejected'
              % (len(places), sum(job.result()[0] for job in a), len(music), len(CHANGES) + 2))


if __name__ == '__main__':
    main()
