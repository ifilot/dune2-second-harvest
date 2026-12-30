"""Run routines of the original DUNE2.EXE v1.0 under an 8086 emulator.

The port replaces the assembly modules of the program by C. This module
lets a test call the original routine, in the bytes of the reference
file, and compare what it returns and writes with the replacement.

  python3 tools/dune2_port_emu.py --self-test

It needs the package unicorn (PYTHONPATH) and the map of the identical
relink, build/original/v100/DUNE2.MAP (make original), or another map given with map=.

Only the resident image is loaded: the 64 resident and library modules,
which include all thirty assembly modules. Overlay code is not present;
a call into an overlay stub fails. The image is placed at segment LOAD,
relocated as DOS does, and nothing else of a DOS machine exists: an
interrupt or a port access reaches the hooks given by the test, or
raises.

  m = Machine()
  ax, dx = m.call('_random_next')              far call, cdecl
  m.call('_name', 5, m.far(buffer))            words pushed right to left
  m.write(segment, offset, data); m.read(segment, offset, count)
  seg = m.alloc(paragraphs)                    zeroed scratch memory
  m.symbol('_name') -> (segment, offset)       loaded, not image-relative
  m.ports_out                                  list of (port, size, value)
  m.on_in = lambda port, size: value
  m.on_int = {0x21: lambda machine: ...}       handler reads and sets regs
  m.reg('ax'), m.set_reg('ax', value)

A far pointer argument takes two words: push offset then segment in the
order of C, that is m.call(name, offset, segment), or use *m.far(seg, off).
"""
import ctypes as C
import mmap
import os
import re
import struct
import sys
from pathlib import Path

from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_16, UC_HOOK_INTR, UC_HOOK_INSN, UC_PROT_ALL
from unicorn import x86_const as X

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import dune2_reference  # noqa: E402

LOAD = 0x1000           # the load segment: image segment 0 is here
STACK_SEG = 0x8000      # 64 KiB of stack
SCRATCH_SEG = 0x9100    # alloc() hands out memory from here up to A000
STUB_SEG = 0x9000       # a HLT: where every call returns to
MEMORY = 0x110000       # bytes

REGS = {name: getattr(X, 'UC_X86_REG_' + name.upper()) for name in
        ('ax', 'bx', 'cx', 'dx', 'si', 'di', 'bp', 'sp', 'ip', 'cs', 'ds', 'es', 'ss',
         'al', 'ah', 'bl', 'bh', 'cl', 'ch', 'dl', 'dh', 'eflags')}


def parse_map(path):
    """The publics of a TLINK map: name -> (image segment, offset), and the
    segments: name -> (start, length) in bytes of the image."""
    text = Path(path).read_text(errors='replace')
    publics, segments = {}, {}
    for start, stop, length, name in re.findall(
            r'^ ([0-9A-F]{5})H ([0-9A-F]{5})H ([0-9A-F]{5})H (\S+)', text, re.M):
        segments.setdefault(name, (int(start, 16), int(length, 16)))
    part = text[text.index('Publics by Value'):]
    for seg, off, name in re.findall(r'^ ([0-9A-F]{4}):([0-9A-F]{4})\s+(?:idle\s+)?(\S+)', part, re.M):
        publics.setdefault(name, (int(seg, 16), int(off, 16)))
    return publics, segments


class Machine:
    def __init__(self, exe=None, map=None, load=LOAD):
        exe = dune2_reference.reference_file(exe or dune2_reference.DEFAULT)
        data = Path(exe).read_bytes()
        if dune2_reference.sha(data) != dune2_reference.ORIGINAL:
            raise ValueError('not the v1.0 reference: %s' % exe)
        (magic, last, pages, nreloc, hdr, _min, _max, _ss, _sp, _sum, _ip, _cs,
         reloc_at) = struct.unpack_from('<2s12H', data)
        if magic != b'MZ':
            raise ValueError('not an MZ file')
        size = pages * 512 - (512 - last if last else 0) - hdr * 16
        image = bytearray(data[hdr * 16:hdr * 16 + size])
        for i in range(nreloc):
            off, seg = struct.unpack_from('<HH', data, reloc_at + 4 * i)
            at = seg * 16 + off
            struct.pack_into('<H', image, at, (struct.unpack_from('<H', image, at)[0] + load) & 0xffff)
        self.load, self.image_size = load, size
        self.publics, self.segments = parse_map(map or ROOT / 'build/original/v100/DUNE2.MAP')
        self.dgroup = load + (self.segments['_DATA'][0] >> 4)
        self.uc = uc = Uc(UC_ARCH_X86, UC_MODE_16)
        self._share_memory(uc)
        uc.mem_write(load * 16, bytes(image))
        uc.mem_write(STUB_SEG * 16, b'\xf4')
        self._number, self._groups = C.c_uint64(), {}
        self._number_at = C.byref(self._number)
        self.next_scratch = SCRATCH_SEG
        self.ports_out, self.on_in, self.on_int = [], None, {}
        uc.hook_add(UC_HOOK_INTR, self._interrupt)
        uc.hook_add(UC_HOOK_INSN, self._in, None, 1, 0, X.UC_X86_INS_IN)
        uc.hook_add(UC_HOOK_INSN, self._out, None, 1, 0, X.UC_X86_INS_OUT)
        self.error = None

    def _share_memory(self, uc):
        """The memory of the machine is a buffer of this process, so that a read
        is a slice of it and not a call of the emulator with a copy of its own:
        most of the time of a check goes into reads of a few bytes. Writes go
        through mem_write as before. (With or without this, the emulator can
        run code that it has translated once as it was before a mem_write over
        it: unicorn 2.1.4, 2026-12-29. Write code before it first runs.)
        MAP_PRIVATE: function_diff.py forks a process for each case, and the
        machine of each has to be its own."""
        self._memory = mmap.mmap(-1, MEMORY, flags=mmap.MAP_PRIVATE | mmap.MAP_ANONYMOUS)
        self._view = view = memoryview(self._memory).toreadonly()
        self._place = C.addressof(C.c_char.from_buffer(self._memory))
        uc.mem_map_ptr(0, MEMORY, UC_PROT_ALL, self._place)
        elsewhere = uc.mem_read

        def mem_read(address, size):
            if address >= 0 and size >= 0 and address + size <= MEMORY:
                return bytearray(view[address:address + size])
            return elsewhere(address, size)         # its error
        uc.mem_read = mem_read

    # Hooks. An exception inside a hook would be lost in the emulator's C
    # frames: keep it and stop.
    def _interrupt(self, uc, number, _user):
        handler = self.on_int.get(number)
        if handler is None:
            self.error = RuntimeError('INT %02Xh at %04X:%04X without a handler' % (
                number, self.reg('cs'), self.reg('ip')))
            uc.emu_stop()
            return
        try:
            handler(self)
        except Exception as error:  # noqa: BLE001
            self.error = error
            uc.emu_stop()

    def _in(self, uc, port, size, _user):
        if self.on_in is None:
            self.error = RuntimeError('IN from port %Xh without a handler' % port)
            uc.emu_stop()
            return 0
        return self.on_in(port, size)

    def _out(self, uc, port, size, value, _user):
        self.ports_out.append((port, size, value))

    # Registers and memory.
    def reg(self, name):
        # As uc.reg_read, without its search for the kind of the register: these are all numbers.
        value = self._number
        value.value = 0
        status = self.uc._do_reg_read(REGS[name], self._number_at)
        if status:
            raise UcError(status)
        return value.value

    def set_reg(self, name, value):
        self._number.value = value
        status = self.uc._do_reg_write(REGS[name], self._number_at)
        if status:
            raise UcError(status)

    def set_regs(self, names, *values):
        """set_reg for each, in this order, in one call of the emulator."""
        if names not in self._groups:
            numbers = (C.c_uint64 * len(names))()
            self._groups[names] = numbers, (C.c_int * len(names))(*(REGS[n] for n in names)), (
                C.c_void_p * len(names))(*(C.addressof(numbers) + 8 * i for i in range(len(names)))), C.c_int(len(names))
        numbers, which, places, count = self._groups[names]
        numbers[:] = values
        status = self.uc._do_reg_write_batch(which, places, count)
        if status:
            raise UcError(status)

    def read(self, seg, off, count):
        at = seg * 16 + off
        if at < 0 or at + count > MEMORY:
            return bytes(self.uc.mem_read(at, count))       # its error
        return bytes(self._view[at:at + count])

    def view(self, seg, off, count):
        """A window on the memory: it shows what is there whenever it is read."""
        at = seg * 16 + off
        if at < 0 or at + count > MEMORY:
            raise ValueError('not in the memory')
        return self._view[at:at + count]

    def write(self, seg, off, data):
        self.uc.mem_write(seg * 16 + off, bytes(data))

    def word(self, seg, off):
        at = seg * 16 + off
        return self._view[at] | self._view[at + 1] << 8

    def set_word(self, seg, off, value):
        self.write(seg, off, struct.pack('<H', value & 0xffff))

    def alloc(self, paragraphs, fill=0):
        seg = self.next_scratch
        if seg + paragraphs > 0xa000:
            raise MemoryError('scratch memory exhausted')
        self.next_scratch += paragraphs
        self.write(seg, 0, bytes([fill]) * (paragraphs * 16))
        return seg

    def symbol(self, name):
        """(loaded segment, offset) of a public; data publics are in DGROUP."""
        seg, off = self.publics[name]
        return self.load + seg, off

    @staticmethod
    def far(seg, off=0):
        """A far pointer as the two argument words of a cdecl call."""
        return off, seg

    def call(self, target, *words, regs=None, limit=20_000_000, near=False):
        """Far call (or near, within the target's segment) with cdecl word
        arguments. DS is DGROUP and DF is clear unless regs says otherwise.
        Returns (AX, DX)."""
        seg, off = self.symbol(target) if isinstance(target, str) else target
        uc = self.uc
        sp = 0xfff0
        for word in reversed(words):
            sp -= 2
            self.set_word(STACK_SEG, sp, word)
        if not near:
            sp -= 2
            self.set_word(STACK_SEG, sp, STUB_SEG)
            sp -= 2
            self.set_word(STACK_SEG, sp, 0)
            until = STUB_SEG * 16
        else:
            # A near return lands in the target's own segment: plant a HLT
            # in the last byte of the first megabyte's scratch stub instead.
            raise NotImplementedError('near calls: call the far wrapper or extend this')
        self.set_regs(('ss', 'sp', 'ds', 'es', 'cs', 'eflags'), STACK_SEG, sp, self.dgroup, self.dgroup, seg, 0x202)
        for name, value in (regs or {}).items():
            self.set_reg(name, value)
        self.error = None
        try:
            uc.emu_start(seg * 16 + off, until, count=limit)
        except UcError as error:
            raise RuntimeError('%s at %04X:%04X' % (error, self.reg('cs'), self.reg('ip'))) from error
        if self.error:
            raise self.error
        if self.reg('cs') * 16 + self.reg('ip') != until:
            raise RuntimeError('no return within %d instructions, at %04X:%04X' % (
                limit, self.reg('cs'), self.reg('ip')))
        if self.reg('sp') != sp + 4:
            raise RuntimeError('stack not balanced: SP %04X, expected %04X' % (self.reg('sp'), sp + 4))
        return self.reg('ax'), self.reg('dx')


def self_test():
    m = Machine()
    # A forked process has a machine of its own: what it does is not seen here.
    seg, off = m.symbol('_random_generator_state')
    child = os.fork()
    if not child:
        before = m.read(seg, off, 4)
        m.call('_random_next')
        m.write(SCRATCH_SEG, 0, b'forked')
        os._exit(0 if m.read(seg, off, 4) != before and m.read(SCRATCH_SEG, 0, 6) == b'forked' else 1)
    assert os.waitpid(child, 0)[1] == 0, 'the machine of a forked process'
    assert m.read(SCRATCH_SEG, 0, 6) != b'forked', 'a write of a forked process is seen in this one'
    seg, off = m.symbol('_random_generator_state')
    assert m.read(seg, off, 4) == bytes.fromhex('76983412'), 'seed'
    got = [m.call('_random_next')[0] for _ in range(8)]

    # The same generator written out from random.asm.
    state = [0x76, 0x98, 0x34]
    want = []
    for _ in range(8):
        carry = (state[0] >> 1) & 1
        al = state[0] >> 2
        state[2], carry = (state[2] << 1 | carry) & 0xff, state[2] >> 7
        state[1], carry = (state[1] << 1 | carry) & 0xff, state[1] >> 7
        al = (al - state[0] - (carry ^ 1)) & 0xff
        state[0] = (state[0] >> 1) | ((al & 1) << 7)
        want.append(state[0] ^ state[1])
    assert got == want, (got, want)

    # Rejection: an interrupt without a handler stops the call.
    scratch = m.alloc(1)
    m.write(scratch, 0, b'\xcd\x21\xcb')
    try:
        m.call((scratch, 0))
    except RuntimeError as error:
        assert 'INT 21h' in str(error)
    else:
        raise AssertionError('INT without handler was accepted')

    # What code writes and what a test writes is read, by each way to read.
    scratch = m.alloc(1)
    m.write(scratch, 0, b'\xb8\x34\x12\x2e\xa3\x08\x00\xcb')      # MOV AX,1234h; MOV CS:[8],AX; RETF
    for value in 0, 0xffff:
        m.set_word(scratch, 8, value)
        assert m.word(scratch, 8) == value, 'set_word'
        assert m.call((scratch, 0))[0] == 0x1234 == m.word(scratch, 8), 'what code wrote'
        assert m.uc.mem_read(scratch * 16 + 8, 2) == m.read(scratch, 8, 2) == b'\x34\x12', 'mem_read'
    for address in MEMORY - 1, -1:
        try:
            m.uc.mem_read(address, 2)
        except (UcError, C.ArgumentError):
            continue
        raise AssertionError('a read outside the memory was accepted')
    print('dune2_port_emu: self-test passed,', len(m.publics), 'publics, first values', got[:4])


if __name__ == '__main__':
    if '--self-test' in sys.argv:
        self_test()
    else:
        print(__doc__)
