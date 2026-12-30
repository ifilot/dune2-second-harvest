"""The original input modules and their replacements side by side, for
keyboard_check.py and mouse_check.py.

Pair holds a Machine with the original DUNE2.EXE and a shared object of the
six C files of src/native/dos/engine/input. What the modules call elsewhere
(drawing, memory, files) is replaced on both sides by the same small stubs
(keyboard_stubs.c, and the methods stub_* here), which log their arguments.
compare() looks at every variable of the modules and at the logs.
"""
import ctypes as C
import os
import random
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
import slots  # noqa: E402
from dune2_port_emu import Machine, STACK_SEG  # noqa: E402

SOURCE = ROOT / 'src/native/dos/engine/input'
MODULES = ('keyboard', 'mousedrv', 'mousehid', 'mousespr', 'mousemov', 'mouselim')
KEYS = 0x2814           # image segment of keyboard.asm
MICE = 0x27CF           # of mousedrv.asm
SLOT, SLOTS = 0x1000, 8


class Difference(Exception):
    """The replacement did something else than the original."""


class InputState(C.Structure):
    _fields_ = [('ring', C.c_uint16 * 128), ('read_index', C.c_uint16),
                ('write_index', C.c_uint16), ('cached_flags', C.c_uint16),
                ('toggle_flags', C.c_uint16), ('cached_toggles', C.c_uint16),
                ('down_bits', C.c_uint8 * 32), ('chain_count', C.c_uint16),
                ('scan_history_index', C.c_uint16), ('extended_prefix', C.c_uint8),
                ('pause_prefix', C.c_uint8), ('enhanced_keyboard', C.c_uint8),
                ('last_modifiers', C.c_uint8), ('scan_failed', C.c_uint8),
                ('installed', C.c_uint8), ('replay_record', C.c_int16 * 4),
                ('record', C.c_int16 * 4), ('escape_callback', C.c_void_p)]


class Driver(C.Structure):
    _fields_ = [(n, C.c_int16) for n in ('x', 'y', 'left', 'right', 'top', 'bottom')] + [
        ('moves', C.c_uint16)]


# Where the variables of keyboard.asm lie in its segment, in the order of
# InputState: (field, offset, bytes).
CODE_FIELDS = [('ring', 0xB1, 256), ('read_index', 0x1B1, 2), ('write_index', 0x1B3, 2),
               ('cached_flags', 0x1B5, 2), ('toggle_flags', 0x1B7, 2),
               ('cached_toggles', 0x1B9, 2), ('down_bits', 0x234, 32),
               ('chain_count', 0x254, 2), ('scan_history_index', 0x256, 2),
               ('extended_prefix', 0x258, 1), ('pause_prefix', 0x259, 1),
               ('enhanced_keyboard', 0xB0, 1), ('last_modifiers', 0x26D, 1),
               ('scan_failed', 0xF78, 1), ('replay_record', 0x63D, 8), ('record', 0xA96, 8)]
WORDS = '''effects_enabled music_enabled input_flags recording_file replay_key replay_delay
replay_x replay_y replay_empty mouse_backing_capacity mouse_sprite_capacity mouse_lock mouse_x
mouse_y mouse_click_x mouse_click_y mouse_x_doubled mouse_hide_depth mouse_left mouse_right
mouse_top mouse_bottom mouse_height mouse_width_columns mouse_hot_x mouse_hot_y mouse_last_x
mouse_last_y mouse_hide_area_state mouse_hide_area_left mouse_hide_area_top
mouse_hide_area_right mouse_hide_area_bottom recording_ticks mouse_x_step mouse_y_step
mouse_x_origin mouse_y_origin'''.split()
BYTES = '''recording_mode mouse_present mouse_disabled mouse_events_enabled mouse_buttons
file_activity'''.split()
POINTERS = ('mouse_backing', 'mouse_sprite', 'mouse_record')


def build(directory, mutation=None):
    """The shared object; mutation = (module, old text, new text)."""
    files = []
    for name in MODULES:
        text = (SOURCE / (name + '.c')).read_text()
        if mutation and mutation[0] == name:
            if text.count(mutation[1]) != 1:
                raise ValueError('mutation text not found once: %r' % (mutation,))
            text = text.replace(mutation[1], mutation[2])
        path = Path(directory) / (name + '.c')
        path.write_text(text)
        files.append(str(path))
    out = Path(directory) / 'input.so'
    subprocess.run(['gcc', '-std=c17', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall',
                    '-Wextra'] + ([] if mutation else ['-Werror']) +
                   ['-I', str(SOURCE), '-o', str(out),
                    str(Path(__file__).with_name('keyboard_stubs.c'))] + files, check=True)
    return C.CDLL(str(out))


def signed(value):
    value &= 0xffff
    return value - 0x10000 if value & 0x8000 else value


class Pair:
    def __init__(self, seed=1, mutation=None):
        self.random = random.Random(seed)
        self.directory = tempfile.TemporaryDirectory()
        self.so = so = build(self.directory.name, mutation)
        self.m = m = Machine()
        self.code = m.load + KEYS
        self.log, self.steps, self.last = [], 0, ''
        for name in ('mouse_sprite_update', 'mouse_record_get'):
            getattr(so, name).restype = C.c_void_p
        so.mouse_sprite_update.argtypes = [C.c_int16, C.c_int16, C.c_void_p]
        so.mouse_record_set.argtypes = [C.c_void_p]
        so.mouse_record_set.restype = None
        # C variables
        self.state = InputState.in_dll(so, 'input_state')
        self.memory = (C.c_uint8 * 0x110000).in_dll(so, 'dos_memory')
        self.driver = Driver.in_dll(so, 'test_driver')
        self.handler_c = C.c_uint8.in_dll(so, 'dos_mouse_handler')
        self.installed_c = C.c_uint8.in_dll(so, 'dos_mouse_installed')
        self.vars = {n: C.c_uint16.in_dll(so, n) for n in WORDS}
        self.vars.update({n: C.c_uint8.in_dll(so, n) for n in BYTES})
        self.rect = (C.c_int16 * 4).in_dll(so, 'mouse_saved_rect')
        self.jump = (C.c_int16 * 18).in_dll(so, 'input_jump_points')
        self.pointers = {n: C.c_void_p.in_dll(so, n) for n in POINTERS}
        self.arena_c = (C.c_uint8 * (SLOT * SLOTS)).in_dll(so, 'test_arena')
        self.shape_c = (C.c_uint8 * 0x1000).in_dll(so, 'test_shape')
        self.log_c = (C.c_int32 * 4096).in_dll(so, 'test_log')
        self.count_c = C.c_int.in_dll(so, 'test_log_count')
        self.file_c = (C.c_uint8 * (1 << 16)).in_dll(so, 'test_file')
        self.file_size_c = C.c_int.in_dll(so, 'test_file_size')
        self.file_at_c = C.c_int.in_dll(so, 'test_file_at')
        self.free_c = C.c_int32.in_dll(so, 'test_free_memory')
        self.fails_c = C.c_int.in_dll(so, 'test_allocate_fails')
        # memory of the original's side
        self.arena = m.alloc(SLOT * SLOTS // 16)
        self.shape = m.alloc(0x100)
        self.scratch = m.alloc(0x100)
        self.stubs = m.alloc(0x40)
        self.stub_at = 0
        self.file, self.file_at, self.free, self.fails, self.allocations = b'', 0, 0, 0, 0
        self.vectors, self.chained = {}, 0
        self.port60 = 0
        self.lost = []
        m.on_in = lambda port, size: self.port60 if port == 0x60 else 0
        m.on_int[0x21] = self.dos
        m.on_int[0x33] = self.mouse_driver
        self.mouse = dict(x=0, y=0, left=0, right=319, top=0, bottom=199, moves=0)
        self.installed, self.handler, self.doubled = 1, 0, 0
        self.numbers = iter(range(0xC0, 0xFF))
        for name, method in (('_page_window_save', self.stub_save),
                             ('_page_window_restore', self.stub_restore),
                             ('_rectangle_to_page', self.stub_to_page),
                             ('_rectangle_from_page', self.stub_from_page),
                             ('_rectangle_size', self.stub_size)):
            seg, off = m.symbol(name)
            stub = self.new_stub(method)
            m.write(seg, off, struct.pack('<HH', stub[1], stub[0]))
        for name, method in (('_raster_draw', self.stub_raster),
                             ('_memory_allocate', self.stub_allocate),
                             ('_memory_release', self.stub_release),
                             ('_memory_largest_free', self.stub_free),
                             ('_resource_decode4', self.stub_decode),
                             ('_file_read', self.stub_read), ('_file_write', self.stub_write),
                             ('_file_close', self.stub_close)):
            m.write(*m.symbol(name), self.interrupt(method) + b'\xcb')
        # recording_control runs in its own bytes; note the call first.
        m.write(*m.symbol('_sprite_scratch'), struct.pack('<HH', 0, self.scratch))
        # Interrupt 9 entered as the processor does it: PUSHF, CALL FAR; the
        # old handler is an IRET that takes note of the call.
        seg, off = m.symbol('_input_irq9')
        self.irq = self.place(b'\x9c\x9a' + struct.pack('<HH', off, seg) + b'\xcb')
        self.old_handler = self.place(self.interrupt(self.stub_chain) + b'\xcf')
        m.write(self.code, 0x25A, struct.pack('<HH', self.old_handler[1], self.old_handler[0]))
        self.escape = self.new_stub(lambda a: self.log.append(15))
        self.present_vector = self.place(b'\x90\x90')
        self.absent_vector = self.place(b'\xcf')
        self.state.installed = 1
        self.views = self.both_views()
        self.compare('start')

    # Code for the original's side.
    def place(self, data):
        at = self.stubs, self.stub_at
        self.m.write(*at, data)
        self.stub_at += len(data)
        return at

    def interrupt(self, method):
        number = next(self.numbers)

        def handler(machine):
            sp = machine.reg('sp')
            method(lambda i: machine.word(STACK_SEG, sp + 4 + 2 * i))
        self.m.on_int[number] = handler
        return bytes((0xCD, number))

    def new_stub(self, method):
        return self.place(self.interrupt(method) + b'\xcb')

    def arena_of(self, off, seg):
        return seg * 16 + off - self.arena * 16 if seg else -1

    def result(self, ax, dx=0):
        self.m.set_reg('ax', ax & 0xffff)
        self.m.set_reg('dx', dx & 0xffff)

    # The stubs, as in keyboard_stubs.c. a(i) = argument word i.
    def stub_save(self, a):
        self.log.append(1)

    def stub_restore(self, a):
        self.log += [2, self.arena_of(a(0), a(1))]

    def stub_to_page(self, a):
        self.log += [3, signed(a(0)), signed(a(1)), signed(a(2)), a(3), self.arena_of(a(4), a(5))]

    def stub_from_page(self, a):
        self.log += [4, signed(a(0)), signed(a(1)), signed(a(2)), a(3), self.arena_of(a(4), a(5))]
        self.m.set_reg('ax', 0x1357)

    def stub_size(self, a):
        self.log += [5, signed(a(0)), a(1)]
        self.m.set_reg('ax', signed(a(0)) * a(1) * 8 & 0xffff)

    def stub_raster(self, a):
        self.log += [6, signed(a(0)), self.arena_of(a(1), a(2)), signed(a(3)), signed(a(4)),
                     signed(a(5)), signed(a(6))]

    def stub_allocate(self, a):
        self.log += [7, a(0) | a(1) << 16, signed(a(2))]
        if self.fails:
            return self.result(0, 0)
        self.allocations += 1
        self.result(0, self.arena + SLOT // 16 * ((self.allocations - 1) % SLOTS))

    def stub_release(self, a):
        self.log += [8, self.arena_of(a(0), a(1))]

    def stub_free(self, a):
        self.log.append(9)
        self.result(self.free, self.free >> 16)

    def stub_decode(self, a):
        source = a(1) * 16 + a(0) - self.shape * 16
        target = a(3) * 16 + a(2) - self.scratch * 16
        self.log += [10, source, target, a(4)]
        data = self.m.read(a(1), a(0), 64)
        self.m.write(a(3), a(2), bytes((data[i & 63] ^ i) & 255 for i in range(a(4))))
        self.m.set_reg('ax', a(4))

    def stub_read(self, a):
        size = a(3) | a(4) << 16
        self.log += [11, signed(a(0)), size]
        data = self.file[self.file_at:self.file_at + size]
        self.file_at += len(data)
        self.m.write(a(2), a(1), data)
        self.result(len(data), len(data) >> 16)

    def stub_write(self, a):
        size = a(3) | a(4) << 16
        self.log += [12, signed(a(0)), size] + list(self.m.read(a(2), a(1), size))
        self.result(size)

    def stub_close(self, a):
        # recording_control(RECORDING_OFF) got here: the C stub logs the call too.
        self.log += [14, signed(a(0))]

    def stub_chain(self, a):
        self.chained += 1

    def dos(self, machine):
        ax = machine.reg('ax')
        number = ax & 255
        if ax >> 8 == 0x35:
            off, seg = self.vectors.get(number, (0, 0))
            machine.set_reg('es', seg)
            machine.set_reg('bx', off)
        elif ax >> 8 == 0x25:
            self.vectors[number] = machine.reg('dx'), machine.reg('ds')
        else:
            raise RuntimeError('INT 21h, AX = %04X' % ax)

    def mouse_driver(self, machine):
        """Interrupt 33h. self.mouse has screen coordinates; when doubled,
        the driver speaks to the program in twice those columns."""
        d, ax, times = self.mouse, machine.reg('ax'), 1 + self.doubled
        cx, dx = signed(machine.reg('cx')), signed(machine.reg('dx'))
        if ax in (4, 7) and self.doubled:
            if cx & 1 or ax == 7 and dx & 1:
                raise Difference('an odd column for a driver that doubles them')
        if ax == 0:
            if not self.installed:
                return
            self.handler = 0
            d.update(left=0, top=0, right=319, bottom=199, x=160, y=100)
            machine.set_reg('ax', 0xffff)
        elif ax == 3:
            machine.set_reg('cx', d['x'] * times)
            machine.set_reg('dx', d['y'])
        elif ax == 4:
            d.update(x=cx // times, y=dx, moves=d['moves'] + 1 & 0xffff)
        elif ax == 7:
            d.update(left=cx // times, right=dx // times)
        elif ax == 8:
            d.update(top=cx, bottom=dx)
        elif ax == 12:
            if cx not in (0, 0x1F):
                raise RuntimeError('events %04X' % cx)
            self.handler = int(cx != 0)
            where = machine.reg('es'), machine.reg('dx')
            if where != machine.symbol('_mouse_callback'):
                raise RuntimeError('handler set at %04X:%04X' % where)
        else:
            raise RuntimeError('INT 33h, AX = %04X' % ax)

    # Both sides at once.
    def set(self, name, value):
        if name in WORDS:
            self.vars[name].value = value & 0xffff
            self.m.set_word(*self.m.symbol('_' + name), value)
        else:
            self.vars[name].value = value & 0xff
            self.m.write(*self.m.symbol('_' + name), bytes((value & 0xff,)))

    def get(self, name):
        return self.vars[name].value

    def set_code(self, name, data):
        """A variable of the code segment, as bytes."""
        offset, size = next((o, s) for n, o, s in CODE_FIELDS if n == name)
        data = bytes(data)
        assert len(data) == size
        self.m.write(self.code, offset, data)
        C.memmove(C.addressof(self.state) + getattr(InputState, name).offset, data, size)

    def set_bios(self, shift, held, state):
        self.memory[0x417], self.memory[0x418], self.memory[0x496] = shift, held, state
        self.m.write(0x40, 0x17, bytes((shift, held)))
        self.m.write(0x40, 0x96, bytes((state,)))

    def set_file(self, data):
        self.file, self.file_at = data, 0
        C.memmove(self.file_c, data, len(data))
        self.file_size_c.value, self.file_at_c.value = len(data), 0

    def set_escape(self, on):
        self.m.write(self.code, 0x7C, struct.pack('<HH', self.escape[1], self.escape[0])
                     if on else bytes(4))
        self.so.test_escape_set(on)

    def both_views(self):
        """[(view, view)] of every variable that has the same bytes on both
        sides: windows into the two memories, which show what is there now."""
        def ours(thing, offset=0, size=None):
            size = C.sizeof(thing) if size is None else size
            return memoryview((C.c_uint8 * size).from_address(C.addressof(thing) + offset)).cast('B')
        names = [n for n in (*WORDS, *BYTES) if n != 'mouse_x_doubled']      # the C has no use for it
        return [(self.m.view(self.code, offset, size), ours(self.state, getattr(InputState, name).offset, size))
                for name, offset, size in CODE_FIELDS] + [
            (self.m.view(*self.m.symbol('_' + n), C.sizeof(self.vars[n])), ours(self.vars[n])) for n in names] + [
            (self.m.view(*self.m.symbol('_mouse_saved_rect'), 8), ours(self.rect)),
            (self.m.view(self.code, 0xC, 36), ours(self.jump))]

    def compare(self, what):
        """Every variable of the six modules, the logs and the file place."""
        self.steps += 1
        # Nearly always all is equal: look for that first. What is not is found again below, by name.
        same = all(original == ours for original, ours in self.views)
        m, wrong = self.m, []

        def check(name, original, ours):
            if original != ours:
                wrong.append('%s: original %s, C %s' % (name, original, ours))
        if not same:
            base = C.addressof(self.state)
            for name, offset, size in CODE_FIELDS:
                check(name, m.read(self.code, offset, size).hex(),
                      C.string_at(base + getattr(InputState, name).offset, size).hex())
            for name in WORDS:
                if name != 'mouse_x_doubled':       # the C has no use for it
                    check(name, m.word(*m.symbol('_' + name)), self.vars[name].value)
            for name in BYTES:
                check(name, m.read(*m.symbol('_' + name), 1)[0], self.vars[name].value)
            check('mouse_saved_rect', m.read(*m.symbol('_mouse_saved_rect'), 8), bytes(self.rect))
            check('input_jump_points', m.read(self.code, 0xC, 36), bytes(self.jump))
            if not wrong:
                raise RuntimeError('the views and the variables do not agree')
        for name in POINTERS:
            off, seg = struct.unpack('<HH', m.read(*m.symbol('_' + name), 4))
            ours = self.pointers[name].value
            check(name, self.arena_of(off, seg),
                  ours - C.addressof(self.arena_c) if ours else -1)
        check('driver', self.mouse, {k: getattr(self.driver, k) for k in self.mouse})
        check('mouse handler', self.handler, self.handler_c.value)
        check('file place', self.file_at, self.file_at_c.value)
        # The original's recording_control is not logged by itself.
        ours = list(self.log_c[:self.count_c.value])
        check('calls', self.log, self.without_control(ours))
        self.log, self.count_c.value = [], 0
        if wrong:
            raise Difference('step %d, %s\n  ' % (self.steps, what) + '\n  '.join(wrong))

    @staticmethod
    def without_control(log):
        """Drop the entries (13, mode) of the C stub."""
        sizes = {1: 1, 2: 2, 3: 6, 4: 6, 5: 3, 6: 7, 7: 3, 8: 2, 9: 1, 10: 4, 11: 3, 13: 2,
                 14: 2, 15: 1}
        out, at = [], 0
        while at < len(log):
            size = 3 + log[at + 2] if log[at] == 12 else sizes[log[at]]
            if log[at] != 13:
                out += log[at:at + size]
            at += size
        return out

    def compare_arena(self, what):
        if self.m.read(self.arena, 0, SLOT * SLOTS) != bytes(self.arena_c):
            raise Difference('step %d, %s: the buffers differ' % (self.steps, what))

    def call(self, name, *words, value=True, signature=None):
        """The same call on both sides; returns the result when equal."""
        ax, _ = self.m.call('_' + name, *[w & 0xffff for w in words])
        ours = getattr(self.so, name)(*[C.c_int16(signed(w)) for w in words]) & 0xffff
        what = '%s(%s)' % (name, ', '.join('%04X' % (w & 0xffff) for w in words))
        if value and ax != ours:
            raise Difference('step %d, %s: original %04X, C %04X' % (self.steps, what, ax, ours))
        self.compare(what)
        return ax if value else None

    def bios_bytes(self):
        """40:17h, 18h and 96h as the original left them."""
        return self.m.read(0x40, 0x17, 2) + self.m.read(0x40, 0x96, 1)

    def scancode(self, code):
        """One byte of the keyboard. Neither side has a BIOS here; the C must
        leave its bytes alone, the original may clear the mark of E0h."""
        self.port60, self.chained = code, 0
        before, bios = self.state.chain_count, self.bios_bytes()
        self.m.call(self.irq)
        self.so.dos_keyboard_scancode(C.c_uint8(code))
        what = 'scan code %02X' % code
        chained = self.state.chain_count - before & 0xffff
        if chained != self.chained:
            raise Difference('step %d, %s: given to the BIOS: original %d, C %d' % (
                self.steps, what, self.chained, chained))
        ours = bytes(self.memory[a] for a in (0x417, 0x418, 0x496))
        cleared = bios if chained else bios[:2] + bytes((bios[2] & 0xFD,))
        if ours != bios or self.bios_bytes() != cleared:
            raise Difference('step %d, %s: BIOS bytes %s, original %s, C %s' % (
                self.steps, what, bios.hex(), self.bios_bytes().hex(), ours.hex()))
        self.set_bios(*bios)
        self.compare(what)

    def mouse_event(self, x, y, buttons):
        """An event of the mouse, in pixels of the screen. The limits are
        kept by the machine layer, not by the six modules."""
        if self.handler:
            self.m.call('_mouse_callback', regs=dict(
                ax=1, bx=buttons, cx=x * (1 + self.doubled) & 0xffff, dx=y & 0xffff))
        self.so.dos_mouse_event(C.c_int16(x), C.c_int16(y), C.c_uint16(buttons))
        self.compare('mouse at %d, %d, buttons %X' % (x, y, buttons))


def run(checks, mutations, script):
    """Run the checks and the mutations, each in a process of its own, several
    at a time. A mutation must end in a Difference (exit 3)."""
    if len(sys.argv) == 3 and sys.argv[1] == '--mutation':
        mutation = mutations[int(sys.argv[2])]
        try:
            for check in checks:
                check(mutation, quick=True)
        except Difference as error:
            print(str(error).splitlines()[0])
            sys.exit(3)
        sys.exit(0)
    if len(sys.argv) == 3 and sys.argv[1] == '--check':
        try:
            print(checks[int(sys.argv[2])](None, quick=False), flush=True)
        except Difference as error:
            print('FAILED %s: %s' % (checks[int(sys.argv[2])].__name__, error), flush=True)
            sys.exit(3)
        sys.exit(0)

    def attempt(word, i):
        return subprocess.run([sys.executable, script, word, str(i)], timeout=1500, capture_output=True, text=True)
    failed = accepted = 0
    with ThreadPoolExecutor(int(os.environ.get('DUNE2_JOBS', slots.AT_ONCE))) as pool:
        # Each has a machine and random numbers of its own: side by side they do what they do in turn.
        whole = [pool.submit(slots.placed, attempt, '--check', i) for i in range(len(checks))]
        changed = [pool.submit(slots.placed, attempt, '--mutation', i) for i in range(len(mutations))]
        for check, job in zip(checks, whole):
            done = job.result()
            print(done.stdout.rstrip(), flush=True)
            if done.returncode:
                failed += 1
                if done.returncode != 3:
                    print('FAILED %s: exit %d\n%s' % (check.__name__, done.returncode, done.stderr[-1500:]), flush=True)
        for mutation, job in zip(mutations, changed):
            done = job.result()
            if done.returncode != 3:
                accepted += 1
                print('NOT REJECTED: %s %r -> %r (exit %d)\n%s' % (
                    *mutation, done.returncode, done.stderr[-1500:]))
    print('rejection: %d of %d changed sources rejected' % (
        len(mutations) - accepted, len(mutations)))
    sys.exit(1 if accepted or failed else 0)
