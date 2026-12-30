"""Compare clock.c, vretrace.c and the timer of machine.c with the original
routines of DUNE2.EXE v1.0, run under the emulator of dune2_port_emu.py.

  python3 tests/native/dos/clock_check.py

One line for each routine with the number of cases. Then the same
comparisons run on versions of the C with one constant changed, and have to
reject them. The exit status is nonzero when anything fails.
"""
import ctypes
import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from dune2_port_emu import Machine  # noqa: E402

DOS = ROOT / 'src/native/dos'
CLOCK = [DOS / 'engine/time/clock.c', DOS / 'engine/time/vretrace.c']
MACHINE = [DOS / 'machine/machine.c', DOS / 'machine/host_clock.c']
FIELDS = [('recording_ticks', ctypes.c_uint16), ('clock_ticks', ctypes.c_uint32),
          ('clock_ui_ticks', ctypes.c_int32), ('clock_game_ticks', ctypes.c_int32),
          ('clock_countdown', ctypes.c_int32), ('clock_flags', ctypes.c_uint16)]
# clock.c and vretrace.c with a port that a test plays, and the handlers that
# other packages write.
STUBS = {
    'port': '#include <stdint.h>\nuint8_t (*port_read)(uint16_t);\n'
            'uint8_t dos_inportb(uint16_t p) { return port_read(p); }\n',
    'input': '#include <stdint.h>\nuint8_t dos_memory[0x110000];\nvoid dos_keyboard_scancode(uint8_t c) { (void)c; }\n'
             'void dos_mouse_event(int16_t x, int16_t y, uint16_t b) { (void)x; (void)y; (void)b; }\n'}
WORK = tempfile.TemporaryDirectory(prefix='clock_check_')
BUILDS = 0


def build(sources, stub, *defines):
    global BUILDS
    BUILDS += 1
    extra = Path(WORK.name) / ('%s.c' % stub)
    extra.write_text(STUBS[stub])
    target = Path(WORK.name) / ('lib%d.so' % BUILDS)
    subprocess.run(['gcc', '-std=c17', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra',
                    '-Werror', *defines, '-o', target, *sources, extra], check=True)
    return ctypes.CDLL(str(target))


class Mismatch(Exception):
    pass


def same(what, got, want):
    if got != want:
        raise Mismatch('%s: C %s, original %s' % (what, got, want))


def check_advance(m, lib):
    """All of DGROUP and the registers, for boundary and random states."""
    rng = random.Random(1)
    edges = [0, 1, 2, 0xffff, 0x10000, 0x7fffffff, 0x80000000, 0xffffffff]
    states = [(e & 0xffff, e, e, e, e, flags) for e in edges for flags in (0, 1, 2, 3, 4, 0x8000, 0xfffc, 0xffff)]
    states += [(rng.getrandbits(16), rng.getrandbits(32), rng.getrandbits(32), rng.getrandbits(32),
                rng.choice(edges + [rng.getrandbits(32)]), rng.getrandbits(16)) for _ in range(2000)]
    seg, start = m.symbol('_recording_ticks')
    same('order of the data', [m.symbol('_' + name) for name, _ in FIELDS],
         [(seg, start + at) for at in (0, 2, 6, 10, 14, 18)])
    cells = [kind.in_dll(lib, name) for name, kind in FIELDS]
    kept = {name: 0x1111 * (i + 1) for i, name in enumerate(('ax', 'bx', 'cx', 'dx', 'si', 'di', 'bp', 'ds', 'es'))}
    for state in states:
        m.write(seg, start, struct.pack('<HIIIIH', *state))
        before = m.read(m.dgroup, 0, 0x10000)
        m.call('_clock_advance', regs=kept)
        same('registers', {name: m.reg(name) for name in kept}, kept)
        after = m.read(m.dgroup, 0, 0x10000)
        for cell, value in zip(cells, state):
            cell.value = value
        lib.dos_timer_tick()
        data = b''.join(bytes(cell) for cell in cells)
        same('clock_advance from %s' % (state,), data, m.read(seg, start, 20))
        at = seg * 16 + start - m.dgroup * 16
        same('the rest of DGROUP', before[:at] + data + before[at + 20:], after)
    return len(states)


def check_noops(m, lib):
    for name in ('clock_start_noop', 'clock_stop_noop'):
        before = m.read(m.dgroup, 0, 0x10000)
        cells = [bytes(kind.in_dll(lib, field)) for field, kind in FIELDS]
        m.call('_' + name)
        getattr(lib, name)()
        same(name, [bytes(kind.in_dll(lib, field)) for field, kind in FIELDS], cells)
        same(name, m.read(m.dgroup, 0, 0x10000), before)
    return 2


def reader(values, log):
    """A port that gives the values one after the other, then the last two
    in turn, so that every wait ends."""
    def read(port, _size=1):
        at = len(log)
        value = values[at] if at < len(values) else values[-1] ^ (8 if at & 1 else 0)
        log.append((port, value))
        if len(log) > 10000:
            raise RuntimeError('endless wait')
        return value
    return read


def played(lib, values, call):
    log = []
    kind = ctypes.CFUNCTYPE(ctypes.c_uint8, ctypes.c_uint16)
    function = kind(reader(values, log))
    ctypes.c_void_p.in_dll(lib, 'port_read').value = ctypes.cast(function, ctypes.c_void_p).value
    return call(), log


def check_read(m, lib):
    lib.retrace_read.restype = ctypes.c_int16
    for value in range(256):
        log = []
        m.on_in = reader([value], log)
        ax, _ = m.call('_retrace_read', regs={'ax': 0xffff})
        same('retrace_read of %02Xh' % value, played(lib, [value], lib.retrace_read), (ax, log))
    return 256


def check_wait(m, lib):
    """The ports read, their order and number, for series of values."""
    rng = random.Random(2)
    lib.retrace_wait.argtypes = [ctypes.c_int16]
    lib.retrace_wait.restype = None
    cases = 0
    for status in (0, 1, 2, 3, 0x7fff, -1, -2, 0x100):
        for _ in range(60):
            values = []
            while len(values) < 40:
                values += [rng.getrandbits(8) & 0xf7 | rng.choice((0, 8))] * rng.randrange(1, 9)
            log = []
            m.on_in = reader(values, log)
            m.call('_retrace_wait', status & 0xffff)
            _, got = played(lib, values, lambda: lib.retrace_wait(status))
            same('retrace_wait(%d)' % status, got, log)
            cases += 1
    return cases


def timer_original(rate, interrupts):
    """Start the clock as driver_initialize does, and a second timer with
    the given rate as driver_install does. Returns the bytes sent to the
    timer chip and, for each interrupt, whether clock_ticks moved."""
    m = Machine()
    stub = m.alloc(2)
    m.write(stub, 0, b'\xcf')                       # the old handler: IRET
    m.write(stub, 1, b'\xcb')                       # the driver's routine: RETF
    seg, off = m.symbol('_timer_irq')
    m.write(stub, 2, b'\x9c\x9a' + struct.pack('<HH', off, seg) + b'\xcb')  # PUSHF, CALL FAR, RETF
    m.write(0, 0x20, struct.pack('<HH', 0, stub))
    m.call('_timer_initialize')

    def add(target, hertz):
        slot, _ = m.call('_timer_register', *m.far(*target))
        m.call('_timer_set_frequency', slot, hertz & 0xffff, hertz >> 16)
        m.call('_timer_start', slot)
    clock_seg, clock_off = m.symbol('_clock_advance')
    add((clock_seg, clock_off), 60)
    if rate:
        add((stub, 1), rate)
    ports = [(port, value) for port, _, value in m.ports_out]
    m.ports_out.clear()
    where = m.symbol('_clock_ticks')
    series, last = [], m.word(*where)
    for _ in range(interrupts):
        m.call((stub, 2))
        now = m.word(*where)
        series.append(now - last)
        last = now
    same('ports of the handler', set(m.ports_out), {(0x20, 1, 0x20)})
    divisor = m.call('_timer_get_divisor')[0]
    return ports, series, divisor


def check_timer(originals, lib):
    """The same bytes to the ports of machine.c, then the ticks of the same
    number of interrupts and the time they take."""
    ticks = ctypes.c_uint32.in_dll(lib, 'clock_ticks')
    lib.machine_time.restype = ctypes.c_uint64

    class Config(ctypes.Structure):
        _fields_ = [('virtual_clock', ctypes.c_bool), ('cycles', ctypes.c_uint32), ('call_ns', ctypes.c_uint32),
                    ('now', ctypes.c_void_p), ('sleep', ctypes.c_void_p), ('poll', ctypes.c_void_p), ('poll_ns', ctypes.c_uint32),
                    ('present', ctypes.c_void_p), ('pointer', ctypes.c_void_p), ('context', ctypes.c_void_p)]
    config = Config(virtual_clock=True)
    cases = 0
    for rate, (ports, series, divisor) in originals.items():
        for programmed in (True, False):
            if not programmed and rate:
                continue                            # the rate machine_init sets
            lib.machine_init(ctypes.byref(config))
            if programmed:
                for port, value in ports:
                    lib.dos_outportb(port, value)
            got, last = [], ticks.value
            for _ in series:
                lib.machine_run_irqs(1)
                got.append(ticks.value - last)
                last = ticks.value
            same('ticks for each interrupt, driver at %d Hz' % rate, got, series)
            same('time, driver at %d Hz' % rate, lib.machine_time(),
                 len(series) * (divisor or 65536) * 10**9 // 1193182)
            cases += len(series)
    return cases


def main():
    m = Machine()
    clock = build(CLOCK, 'port')
    originals = {rate: timer_original(rate, 1000) for rate in (0, 72, 120, 292)}
    for name, check, subject in (
            ('clock_advance / dos_timer_tick', check_advance, (m, clock)),
            ('clock_start_noop, clock_stop_noop', check_noops, (m, clock)),
            ('retrace_read', check_read, (m, clock)),
            ('retrace_wait', check_wait, (m, clock)),
            ('timer_irq, slot of the clock', check_timer, (originals, build(CLOCK[:1] + MACHINE, 'input')))):
        print('%-36s %5d cases agree' % (name, check(*subject)))
    for rate, (ports, series, divisor) in originals.items():
        print('  driver at %3d Hz: divisor %5d, %.3f interrupts a second, %.3f ticks a second, first ticks %s' % (
            rate, divisor, 1193182 / divisor, 1193182 / divisor * sum(series) / len(series),
            ''.join(map(str, series[:16]))))

    failed = 0
    for name, check, sources, stub, define in (
            ('CLOCK_GAME_BIT=4', check_advance, CLOCK, 'port', '-DCLOCK_GAME_BIT=4'),
            ('CLOCK_UI_BIT=2', check_advance, CLOCK, 'port', '-DCLOCK_UI_BIT=2'),
            ('RETRACE_BIT=1, read', check_read, CLOCK, 'port', '-DRETRACE_BIT=1'),
            ('RETRACE_BIT=1, wait', check_wait, CLOCK, 'port', '-DRETRACE_BIT=1'),
            ('CLOCK_PERIOD=16667u', check_timer, CLOCK[:1] + MACHINE, 'input', '-DCLOCK_PERIOD=16667u')):
        lib = build(sources, stub, define)
        try:
            check(originals if check is check_timer else m, lib)
        except Mismatch as error:
            print('rejected as it must be: %-20s %s' % (name, str(error)[:80]))
        else:
            print('NOT REJECTED: %s' % name)
            failed = 1
    return failed


if __name__ == '__main__':
    try:
        sys.exit(main())
    except Mismatch as error:
        sys.exit('clock_check: %s' % error)
