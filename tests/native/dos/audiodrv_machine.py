"""The two sides of the sound checks: the original routines under the 8086
emulator with a model of the hardware around them, and the C of
src/native/dos/sound as a shared object.

Used by audiodrv_check.py and sounddrv_check.py."""
import ctypes as C
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from capstone import CS_ARCH_X86, CS_MODE_16, Cs  # noqa: E402
from unicorn import UC_HOOK_CODE, UcError  # noqa: E402

from dune2_native_assets import archive, formats  # noqa: E402
from dune2_port_emu import STACK_SEG, STUB_SEG, Machine  # noqa: E402

GAME = ROOT / 'binaries/game-v1.0'
SOUND = ROOT / 'src/native/dos/sound'
HERE = Path(__file__).resolve().parent
HZ = 1193182
FNV = 2166136261


def fnv(data):
    h = FNV
    for b in data:
        h = ((h ^ b) * 16777619) & 0xffffffff
    return h


def game_files():
    """The members of all archives that hold sound."""
    out = {}
    for name in ('SOUND.PAK', 'VOC.PAK', 'ATRE.PAK', 'HARK.PAK', 'ORDOS.PAK', 'MERC.PAK', 'INTROVOC.PAK'):
        data = (GAME / name).read_bytes()
        for key, _, member in formats.parse_pak(data):
            if key.endswith(('.DRV', '.ADV', '.ADL', '.VOC')):
                out.setdefault(key, member)
    return out


# --------------------------------------------------------------------------
# The host side.

_work = tempfile.TemporaryDirectory(prefix='port-sound-')


def build(name, defines=(), sources=None, output='stub'):
    """Compile the module with the stubs; returns the path of the object."""
    work = Path(_work.name)
    out = work / (name + '.so')
    sources = sources or ['audiodrv.c', 'sbdig.c', 'alfxdrv.c', 'sounddrv.c']
    files = [SOUND / s for s in sources] + [HERE / 'sounddrv_stubs.c', ROOT / 'src/native/sound/alfx.c']
    if output == 'real':
        files += [SOUND / 'output.c', ROOT / 'src/native/vendor/nuked-opl3/opl3.c']
        defines = [*defines, '-DREAL_OUTPUT']
    command = ['gcc', '-std=gnu17', '-shared', '-fPIC', '-fsigned-char', '-O1', '-fno-inline', '-Wall', '-Wextra',
               '-Wno-unused-parameter', '-I', str(ROOT / 'src/native'), '-I', str(ROOT / 'src/native/dos'),
               '-I', str(ROOT / 'src/native/vendor/nuked-opl3'), *defines,
               *map(str, files), '-o', str(out)]
    done = subprocess.run(command, capture_output=True, text=True)
    if done.returncode or done.stderr:
        print(done.stderr)
    if done.returncode:
        raise SystemExit('does not compile')
    return out


class Host:
    """The shared object. Static data is reached through the symbol table."""

    def __init__(self, path):
        # Every instance gets its own copy, and with it fresh static data.
        self.file = tempfile.NamedTemporaryFile(prefix='h', suffix='.so', dir=_work.name)
        self.file.write(Path(path).read_bytes())
        self.file.flush()
        self.lib = C.CDLL(self.file.name)
        self.table = {}
        for line in subprocess.check_output(['nm', str(path)], text=True).splitlines():
            part = line.split()
            if len(part) == 3:
                self.table.setdefault(part[2], int(part[0], 16))
        self.base = C.addressof(C.c_int.in_dll(self.lib, 'stub_blocks')) - self.table['stub_blocks']
        self.keep = []

    def at(self, name, kind):
        return kind.from_address(self.base + self.table[name])

    def call(self, name, *args, result=C.c_int16):
        function = getattr(self.lib, name)
        function.restype = result
        return function(*args)

    def static(self, name, result, *types):
        return C.CFUNCTYPE(result, *types)(self.base + self.table[name])

    def file_add(self, name, data):
        buffer = C.create_string_buffer(data, len(data))
        self.keep.append(buffer)
        self.lib.stub_file(name.encode(), buffer, len(data))

    def log(self):
        size = self.at('stub_log_at', C.c_size_t)
        text = C.string_at(self.base + self.table['stub_log'], size.value).decode('latin1')
        size.value = 0
        return text.splitlines()

    def events(self):
        class Event(C.Structure):
            _fields_ = [('when', C.c_uint64), ('kind', C.c_uint32), ('a', C.c_uint32), ('b', C.c_uint32),
                        ('crc', C.c_uint32)]
        count = self.at('stub_event_count', C.c_int)
        found = self.at('stub_events', Event * count.value)
        out = [(e.when, e.kind, e.a, e.b, e.crc) for e in found]
        count.value = 0
        return out

    def ports(self):
        count = self.at('stub_port_count', C.c_int)
        out = [(v >> 8, v & 255) for v in self.at('stub_ports', C.c_uint32 * count.value)]
        count.value = 0
        return out


# --------------------------------------------------------------------------
# The DOS side.

AUDIODRV = 0x258b       # image segment of audiodrv.asm
DRIVER_STATE = 38       # bytes of struct driver_state


class Dos(Machine):
    """The original, with stubs for the files, the memory and the waits, an
    interval timer, an OPL that is only written, and a Sound Blaster at 220h
    with interrupt 7 and DMA channel 1."""

    def __init__(self, files=()):
        self.now = 0            # of the clock with HZ
        self.log_lines, self.event_list, self.port_list = [], [], []
        self.files = dict(files)
        self.stubs, self.depth, self.pending = {}, 0, None
        super().__init__()
        self.audio = self.load + AUDIODRV
        self.on_in = self._port_in
        self.on_int = {0xf1: Dos._stub, 0xf2: Dos._bios, 0xf3: Dos._callback}
        self.bios_ticks = 0
        self.callback = None
        # A BIOS handler for IRQ 0, and the port of the display.
        self.small = self.alloc(64)
        self.write(self.small, 0, b'\xcd\xf2\xcf')
        self.set_word(0, 0x20, 0)
        self.set_word(0, 0x22, self.small)
        self.set_word(0x40, 0x63, 0x3d4)
        self.latch = self.retrace = 0
        # The Sound Blaster and the DMA controller.
        self.dsp_wants, self.dsp_command, self.dsp_data = 0, 0, []
        self.dma, self.flip = {2: 0, 3: 0}, 0
        self.end = None         # when the transfer ends
        self.constant, self.answer = 0, []
        self.in_card, self.more, self.sb_image = False, False, None
        # Memory: banks at 5000h and 5400h, the bytes behind them stay 0.
        self.blocks, self.block_count, self.free_bytes = {}, 0, 500000
        self.spaces = [[0x6400, 0x8000], [self.next_scratch, 0x9ff0]]
        self.handles = {}
        self._patches()

    # Execution. An interrupt can be put between two instructions.
    def _run(self):
        until = STUB_SEG * 16
        while True:
            try:
                self.uc.emu_start(self.reg('cs') * 16 + self.reg('ip'), until, count=20_000_000)
            except UcError as error:
                raise RuntimeError('%s at %04X:%04X' % (error, self.reg('cs'), self.reg('ip'))) from error
            if self.error:
                raise self.error
            if self.pending:
                job, self.pending = self.pending, None
                job()
            elif self.reg('cs') == STUB_SEG:       # in front of its HLT, or behind
                return
            else:
                raise RuntimeError('stopped at %04X:%04X' % (self.reg('cs'), self.reg('ip')))

    def call(self, target, *words):
        seg, off = self.symbol(target) if isinstance(target, str) else target
        sp = 0xfff0
        for word in (*reversed(words), STUB_SEG, 0):
            sp -= 2
            self.set_word(STACK_SEG, sp, word)
        for name, value in (('ss', STACK_SEG), ('sp', sp), ('ds', self.dgroup), ('es', self.dgroup),
                            ('cs', seg), ('ip', off), ('eflags', 0x202)):
            self.set_reg(name, value)
        self.error = None
        self.depth += 1
        self._run()
        self.depth -= 1
        if self.reg('sp') != sp + 4:
            raise RuntimeError('stack not balanced')
        return self.reg('ax'), self.reg('dx')

    def interrupt(self, vector):
        """Run the handler of a vector to its IRET. It returns to the stub;
        the registers of the interrupted code are put back here."""
        off, seg = struct.unpack('<HH', self.read(0, vector * 4, 4))
        saved = {name: self.reg(name) for name in ('ax', 'bx', 'cx', 'dx', 'si', 'di', 'bp', 'sp', 'ds', 'es', 'ss',
                                                   'cs', 'ip', 'eflags')} if self.depth else None
        if not saved:
            self.set_reg('ss', STACK_SEG)
            self.set_reg('sp', 0xfff0)
        sp = self.reg('sp')
        for word in (0x202, STUB_SEG, 0):
            sp -= 2
            self.set_word(self.reg('ss'), sp, word)
        for name, value in (('sp', sp), ('cs', seg), ('ip', off), ('eflags', 2)):
            self.set_reg(name, value)
        self.error = None
        self._run()
        if self.reg('sp') != sp + 6:
            raise RuntimeError('stack not balanced by the handler')
        for name, value in (saved or {}).items():
            self.set_reg(name, value)

    def timer_installed(self):
        return self.word(0, 0x20) == self.symbol('_timer_irq')[1] and self.word(0, 0x22) == self.audio

    def tick(self):
        """One period of the interval timer, with the card's interrupts."""
        clock = self.now + (self.word(self.audio, 0x130) or 65536)
        while self.end is not None and self.end <= clock:
            self.now, self.end = self.end, None
            self.dma[3] = 0xffff
            self.answer = [255]
            self.more = self.sb_image and self.read(self.sb_image, 0x11e, 4) != bytes(4)
            self.in_card = True
            self.interrupt(0x0f)
            self.in_card = self.more = False
        self.now = clock
        self.interrupt(8)

    def _later(self, job):
        self.pending = job
        self.uc.emu_stop()

    # Hooks.
    def _bios(self):
        self.bios_ticks += 1

    def _callback(self):
        if self.callback:
            self.callback(self.reg('cs'), self.reg('ip'))

    def _stub(self):
        at = self.reg('cs') * 16 + self.reg('ip')
        handler = self.stubs.get(at) or self.stubs.get(at - 2)
        result = handler()
        if result is not None:
            self.set_reg('ax', result & 0xffff)
            self.set_reg('dx', (result >> 16) & 0xffff)

    def patch(self, name, handler):
        seg, off = self.symbol(name)
        self.write(seg, off, b'\xcd\xf1\xcb')
        self.stubs[seg * 16 + off] = handler

    def arg(self, index):
        return self.word(self.reg('ss'), self.reg('sp') + 4 + 2 * index)

    def arg32(self, index):
        return self.arg(index) | self.arg(index + 1) << 16

    def text(self, index):
        off, seg = self.arg(index), self.arg(index + 1)
        return self.read(seg, off, 80).split(b'\0')[0].decode('latin1')

    def say(self, *words):
        self.log_lines.append(' '.join(map(str, words)))

    def log(self):
        out, self.log_lines = self.log_lines, []
        return out

    def events(self):
        out, self.event_list = self.event_list, []
        return [(when, kind, a, b, fnv(crc) if kind == 1 else 0) for when, kind, a, b, crc in out]

    def ports(self):
        out, self.port_list = self.port_list, []
        return out

    # Memory.
    def block(self, size, extended=False, driver=False, bank=False):
        paragraphs = (size + 15) // 16 + 1
        if bank:
            seg = next(s for s in (0x5000, 0x5400) if s not in self.blocks)
            self.write(seg, 0, bytes(16384))
            space = None
        else:
            space = next(s for s in self.spaces if s[1] - s[0] >= paragraphs)
            seg = space[0]
            space[0] += paragraphs
            self.write(seg, 0, bytes(size))
        if not driver:
            self.block_count += 1
        self.blocks[seg] = (1000 if driver else self.block_count, size, extended, paragraphs, bank)
        return seg

    def number(self, off, seg):
        if not off and not seg:
            return 0
        assert off == 0, (off, seg)
        return self.blocks[seg][0]

    def release(self, seg):
        paragraphs, bank = self.blocks.pop(seg)[3:]
        if bank:
            return
        self.spaces.append([seg, seg + paragraphs])
        self.spaces.sort()
        merged = [self.spaces[0]]
        for low, high in self.spaces[1:]:
            if merged[-1][1] == low:
                merged[-1][1] = high
            else:
                merged.append([low, high])
        self.spaces = merged

    def _patches(self):
        def find():
            self.say('find', self.text(0))
            return int(self.text(0).upper() in self.files)

        def file_open():
            h = 1
            while h in self.handles:
                h += 1
            self.handles[h] = [self.files[self.text(0).upper()], 0]
            self.say('open', self.text(0), self.arg(2), '=', h)
            return h

        def close():
            self.say('close', self.arg(0))
            del self.handles[self.arg(0)]

        def read():
            h, size = self.handles[self.arg(0)], self.arg32(3)
            self.say('read', self.arg(0), size)
            data = h[0][h[1]:h[1] + size]
            h[1] += len(data)
            self.write(self.arg(2), self.arg(1), data)
            return len(data)

        def seek():
            self.say('seek', self.arg(0), self.arg32(1), self.arg(3))
            self.handles[self.arg(0)][1] = self.arg32(1)
            return self.arg32(1)

        def allocate():
            size, mode = self.arg32(0), self.arg(2)
            seg = self.block(size, bool(mode & 0x40), bank=bool(mode & 0x20))
            self.say('allocate', size, '%02x' % mode, '=', self.block_count)
            return seg << 16

        def release():
            if self.arg32(0):
                self.say('release', self.number(self.arg(0), self.arg(1)))
                self.release(self.arg(1))

        def load():
            name, mode = self.text(0).upper(), self.arg(2)
            driver = name.endswith(('.DRV', '.ADV'))
            seg = self.block(len(self.files[name]), bool(mode & 0x40), driver)
            self.write(seg, 0, self.files[name])
            if name == 'SBDIG.ADV':
                self.sb_image = seg
            if name == 'ALFX.DRV':
                self.alfx_image = seg
            if not driver:
                self.say('resource', name, '%02x' % mode, '=', self.block_count)
            return seg << 16

        def read_file():
            name, size = self.text(0).upper(), self.arg32(4)
            self.say('load', name, size)
            data = self.files[name][:size]
            self.write(self.arg(3), self.arg(2), data)
            return len(data)

        def copy():
            size = self.arg32(4)
            self.say('copy', size)
            self.write(self.arg(3), self.arg(2), self.read(self.arg(1), self.arg(0), size))

        def wait():
            count = self.arg(0)
            self.say('wait', count)

            def turns():
                for _ in range(count):
                    target = self.ticks() + 1
                    while target >= self.ticks():
                        self.tick()
            self._later(turns)

        self.patch('_file_find', find)
        self.patch('_file_open', file_open)
        self.patch('_file_close', close)
        self.patch('_file_read', read)
        self.patch('_file_seek', seek)
        self.patch('_file_size', lambda: len(self.handles[self.arg(0)][0]))
        self.patch('_memory_allocate', allocate)
        self.patch('_memory_release', release)
        self.patch('_memory_largest_free', lambda: self.free_bytes)
        self.patch('_resource_load', load)
        self.patch('_resource_read_file', read_file)
        self.patch('_memory_copy', copy)
        self.patch('_pool_contains', lambda: int(self.arg32(0) != 0 and self.blocks[self.arg(1)][2]))
        self.patch('_pool_block_size', lambda: self.blocks[self.arg(1)][1])
        self.patch('_console_print_at', lambda: self.say(
            'print', self.text(0)[:10], self.arg(2), self.arg(3), self.arg(4)))
        self.patch('_clock_wait', wait)
        self.patch('_getenv', lambda: 0)
        # The loop of driver_callable_play that waits for the driver: put an
        # interrupt in front of each new turn.
        seg, off = self.symbol('_driver_callable_play')
        decoder = Cs(CS_ARCH_X86, CS_MODE_16)
        code = list(decoder.disasm(self.read(seg, off, 0x120), off))
        test = next(i for i, x in enumerate(code) if x.mnemonic == 'test' and x.op_str.endswith(', 8'))
        jump = code[test + 1]
        assert jump.mnemonic == 'jne'
        head = seg * 16 + int(jump.op_str, 16)
        self.spun = False

        def at_jump(uc, address, size, _user):
            self.spun = not self.reg('eflags') & 0x40

        def at_head(uc, address, size, _user):
            if self.spun:
                self.spun = False
                self._later(self.tick)
        here = seg * 16 + jump.address
        self.uc.hook_add(UC_HOOK_CODE, at_jump, None, here, here)
        self.uc.hook_add(UC_HOOK_CODE, at_head, None, head, head)

    def ticks(self):
        return struct.unpack('<I', self.read(self.dgroup, self.symbol('_clock_ticks')[1], 4))[0]

    # The hardware.
    def _port_in(self, port, size):
        if port == 0x3da:
            self.retrace += 1
            if self.end is not None and self.in_detect:
                # The test transfer of the driver ends at once.
                self.end = None
                self._later(lambda: self.interrupt(0x0f))
            return 8 if self.retrace & 2 else 0
        if port == 0x22e:
            return 0xff if self.answer else 0x7f
        if port == 0x22a:
            return self.answer.pop(0) if self.answer else 0xff
        if port == 0x22c:
            return 0x7f
        if port == 3:
            self.flip ^= 1
            return self.dma[3] & 255 if self.flip else self.dma[3] >> 8
        return 0

    @property
    def in_detect(self):
        return self.reg('cs') == self.sb_image and not self.playing_voc()

    def playing_voc(self):
        return self.word(self.sb_image, 0x14c) == 2

    def _out(self, uc, port, size, value, _user):
        if port in (0x20, 0x40, 0x43) and self.reg('cs') == self.audio:
            self.port_list.append((port, value))
        elif port == 0x388:
            self.latch = value
        elif port == 0x389:
            self.event_list.append((self.now, 0, self.latch, value, b''))
        elif port == 0x226 and value == 0:
            self.answer, self.dsp_wants, self.end = [0xaa], 0, None
        elif port == 0x0c:
            self.flip = 0
        elif port in (2, 3):
            self.flip ^= 1
            old = self.dma[port]
            self.dma[port] = (old & 0xff00 | value) if self.flip else (old & 255 | value << 8)
        elif port == 0x83:
            self.page = value
        elif port == 0x22c:
            self._dsp(value)

    def _dsp(self, value):
        if self.dsp_wants:
            self.dsp_data.append(value)
            self.dsp_wants -= 1
            if self.dsp_wants:
                return
        else:
            self.dsp_command, self.dsp_data = value, []
            self.dsp_wants = {0x14: 2, 0x80: 2, 0x40: 1}.get(value, 0)
            if self.dsp_wants:
                return
        data = self.dsp_data
        if self.dsp_command == 0x40:
            self.constant = data[0]
        elif self.dsp_command == 0xd0:
            if not self.in_card and self.sb_image:
                self.end = None
                self.event_list.append((self.now, 2, 0, 0, b''))
        elif self.dsp_command in (0x14, 0x80):
            count = (data[0] | data[1] << 8) + 1
            self.end = self.now + -(-count * (256 - self.constant) * HZ // 1000000)
            if self.dsp_command == 0x14 and self.playing_voc():
                pcm = self.read(0, self.page << 16 | self.dma[2], count)
                if self.more:
                    when, kind, had, period, old = self.event_list[self.piece]
                    self.event_list[self.piece] = (when, kind, had + count, period, old + pcm)
                else:
                    self.piece = len(self.event_list)
                    self.event_list.append((self.now, 1, count, 256 - self.constant, pcm))
