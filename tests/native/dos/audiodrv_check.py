"""Compare src/native/dos/sound/audiodrv.c with the routines of the original
audiodrv.asm: random sequences of calls on both, and after each call the
results, all state of the timers and the driver slots, the ports written
(interval timer and interrupt controller) and the calls that came out of the
module: timer callbacks, and commands of a driver with their arguments.

  python3 tests/native/dos/audiodrv_check.py"""
import ctypes as C
import random
import struct
import sys

from audiodrv_machine import SOUND, Dos, Host, build

SLOTS = 16


def signed(value):
    return value - 65536 if value > 32767 else value


class Timers:
    """Both sides with the same twenty callbacks. Numbers 16 to 19 call the
    module again from inside the interrupt."""

    ACTIONS = {16: ('_timer_set_frequency', 0, 200, 0), 17: ('_timer_release', 1), 18: ('_timer_start', 2),
               19: ('_timer_set_period_raw', 1, 9000, 0)}

    def __init__(self, path):
        self.dos, self.host = Dos(), Host(path)
        self.host.lib.stub_bios()
        self.said, self.heard = [], []
        self.dos.callback = lambda cs, ip: self.said.append((ip - 0x100) // 32)
        self.make_callbacks()

    def make_callbacks(self):
        self.functions = []
        kind = C.CFUNCTYPE(None)
        for n in range(20):
            code = b'\xcd\xf3'
            action = self.ACTIONS.get(n)
            if action:
                seg, off = self.dos.symbol(action[0])
                for word in reversed(action[1:]):
                    code += b'\xb8' + struct.pack('<H', word) + b'\x50'
                code += b'\x9a' + struct.pack('<HH', off, seg) + b'\x83\xc4' + bytes([2 * len(action) - 2])
            self.dos.write(self.dos.small, 0x100 + 32 * n, code + b'\xcb')

            def routine(n=n, action=action):
                self.heard.append(n)
                if action:
                    self.host_call(action[0], *action[1:])
            self.functions.append(kind(routine))

    def host_call(self, name, *words):
        lib = self.host.lib
        if name in ('_timer_set_frequency', '_timer_set_period_raw'):
            lib[name[1:]](C.c_int16(words[0]), C.c_uint32(words[1] | words[2] << 16))
            return None
        lib[name[1:]].restype = C.c_int16
        return lib[name[1:]](*(C.c_int16(w) for w in words))

    def state(self):
        d, a, h = self.dos, self.dos.audio, self.host
        dos = (struct.unpack('<2H', d.read(a, 0x0e, 4)), struct.unpack('<17H', d.read(a, 0x78, 34)),
               struct.unpack('<17I', d.read(a, 0x9a, 68)), struct.unpack('<17I', d.read(a, 0xde, 68)),
               struct.unpack('<I', d.read(a, 0x122, 4))[0], d.word(a, 0x12a), d.word(a, 0x130),
               d.timer_installed(), d.bios_ticks, tuple(self.said))
        host = ((h.at('timer_count', C.c_uint16).value, h.at('timer_irq_busy', C.c_uint16).value),
                tuple(h.at('timer_states', C.c_uint16 * 17)), tuple(h.at('timer_elapsed', C.c_uint32 * 17)),
                tuple(h.at('timer_periods', C.c_uint32 * 17)), h.at('tick_period', C.c_uint32).value,
                h.at('timer_current', C.c_uint16).value, h.at('pit_divisor', C.c_uint16).value,
                h.at('timer_irq_installed', C.c_int16).value != 0, h.at('stub_bios_ticks', C.c_int).value,
                tuple(self.heard))
        return dos, host

    def step(self, name, *words):
        if name == 'tick':
            if self.dos.timer_installed():
                self.dos.interrupt(8)
                self.host.lib.timer_irq()
        elif name == '_timer_register':
            got = signed(self.dos.call(name, 0x100 + 32 * words[0], self.dos.small)[0])
            self.host.lib.timer_register.restype = C.c_int16
            want = self.host.lib.timer_register(self.functions[words[0]])
            assert got == want, (name, got, want)
        else:
            self.dos.call(name, *(w & 0xffff for w in words))
            self.host_call(name, *words)
            if name == '_timer_get_divisor':
                assert self.dos.reg('ax') == self.host_call(name) & 0xffff
        dos, host = self.state()
        assert dos == host, '%s%s\n  DOS  %s\n  host %s' % (name, words, dos, host)
        ports = self.dos.ports(), self.host.ports()
        assert ports[0] == ports[1], (name, words, ports)


def timers(path, runs=40, steps=250, seed=1):
    rng = random.Random(seed)
    count = {}
    for run in range(runs):
        t = Timers(path)
        t.step('_timer_initialize')
        full = run % 8 == 7     # sixteen timers and one more
        for step in range(steps):
            slot = rng.choice([0, 0, 1, 1, 2, 3, 4, 5, 15, 16]) if not full else rng.randrange(17)
            what = rng.random()
            if what < .5:
                job = ('tick',)
            elif what < .62 or (full and step < 40):
                job = ('_timer_register', rng.choice(range(16)) if run % 2 else rng.randrange(20))
            elif what < .74:
                # Not 54920..54924 us, where the DIV of timer_set_tick
                # overflows.
                rate = rng.choice([60, 72, 292, 120, 19, 18, 1000, 5000, 1, 70000, rng.randrange(19, 4000)])
                job = ('_timer_set_frequency', slot, rate & 0xffff, rate >> 16)
            elif what < .78:
                us = rng.choice([0, 1, 54919, 54925, 65535, 65536, 200000, rng.randrange(54919)])
                job = ('_timer_set_period_raw', slot, us & 0xffff, us >> 16)
            elif what < .80:
                job = ('_timer_set_interval', slot, rng.choice([0, 1, 65529, rng.randrange(1, 65530)]))
            elif what < .90:
                job = ('_timer_start', slot)
            elif what < .93:
                job = ('_timer_pause', slot)
            elif what < .96:
                job = ('_timer_release', rng.choice([slot, slot, -1]))
            else:
                job = (rng.choice(['_timer_start_all', '_timer_pause_all', '_timer_get_divisor', '_timer_release_all',
                                   '_timer_start_all']),)
            if job[0] == 'tick' and not t.dos.timer_installed():
                continue
            t.step(*job)
            name = 'timer_irq' if job[0] == 'tick' else job[0]
            count[name] = count.get(name, 0) + 1
        count['callbacks called'] = count.get('callbacks called', 0) + len(t.said) + t.dos.bios_ticks
    return count


# --------------------------------------------------------------------------
# Drivers. The fake driver logs the command and the words of its arguments.

# Command, routine of the module, argument letters: h word, p far pointer.
COMMANDS = [
    (0x65, 'audio_driver_detect', 'hhhhh'), (0x7b, 'audio_voc_select', 'hph'), (0x85, 'audio_voc_convert', 'hph'),
    (0x7c, 'audio_play_get_state', 'h'), (0x7d, 'audio_play_start', 'h'), (0x7e, 'audio_play_stop', 'h'),
    (0x81, 'audio_play_set_volume', 'hh'), (0x96, 'audio_sequence_state_size', 'h'),
    (0x97, 'audio_sequence_register', 'hphpp'), (0x98, 'audio_sequence_release', 'hh'),
    (0x99, 'audio_auxiliary_size', 'h'), (0x9a, 'audio_auxiliary_set', 'hph'),
    (0x9b, 'audio_timbre_request', 'hh'), (0x9c, 'audio_timbre_install', 'hhhp'),
    (0xaa, 'audio_sequence_start', 'hh'), (0xab, 'audio_sequence_stop', 'hh'),
    (0xae, 'audio_sequence_get_state', 'hh'), (0xb1, 'audio_sequence_set_volume', 'hhhh'),
    (0xc1, 'audio_channel_unlock', 'hh')]
VOID = {0x7b, 0x85, 0x7d, 0x7e, 0x81, 0x98, 0x9a, 0x9c, 0xaa, 0xab, 0xb1, 0xc1}
OTHER = {0x64: 'hp', 0x66: 'hhhhh', 0x67: '', 0x68: 'hp'}
SIGNATURES = {**{c: s for c, _, s in COMMANDS}, **OTHER}


class HostCommand(C.Structure):
    _fields_ = [('number', C.c_int16), ('routine', C.c_void_p)]


class HostImage(C.Structure):
    _fields_ = [('table_at', C.c_uint16), ('signature', C.c_char * 14), ('commands', C.c_void_p)]


class HostInfo(C.Structure):
    _fields_ = [('version', C.c_uint16), ('kind', C.c_int16), ('identifier', C.c_char * 4),
                ('names', C.c_char_p), ('port', C.c_int16), ('irq', C.c_int16), ('dma', C.c_int16),
                ('irq_copy', C.c_int16), ('rate', C.c_int16)]


class Fake:
    """One engine driver in both forms. answer(command) gives AX; pointers in
    the log go through name_dos and name_host."""

    def __init__(self, dos, host, commands, version=0xc8, rate=-1, info=True, identifier=b'ABC\0', signature=b'Copy',
                 seg=None):
        self.dos, self.host = dos, host
        self.said, self.heard = [], []
        self.answer = lambda command, said: 0
        self.name_dos = lambda off, seg: off | seg << 16
        self.name_host = lambda p: p or 0
        table = 0x40
        text = struct.pack('<H', table) + signature
        text = text.ljust(16, b'\0') + struct.pack('<HH4sHH5h', version, 3, identifier, 0, 0, 0x220, 7, 1, -1, rate)
        text = text.ljust(table, b'\0')
        code = table + 4 * len(commands) + 4
        self.places = {}
        for n, command in enumerate(commands):
            text += struct.pack('<HH', command, code + 4 * n)
            self.places[code + 4 * n + 2] = command
        text += b'\xff\xff\0\0' + b'\xcd\xf3\xcb\x90' * len(commands)
        self.image = text
        self.info = info
        self.seg = seg
        if seg:
            dos.write(seg, 0, text)
        # The host form.
        self.host_info = HostInfo(version, 3, identifier, b'', 0x220, 7, 1, -1, rate)
        self.keep = []
        rows = (HostCommand * (len(commands) + 1))()
        for row, command in zip(rows, commands):
            row.number = command
            row.routine = C.cast(self.host_routine(command), C.c_void_p).value
        rows[len(commands)].number = -1
        self.rows = rows
        self.host_image = HostImage(table, signature, C.addressof(rows))

    def host_routine(self, command):
        result = C.c_void_p if command == 0x64 else C.c_int16
        kinds = [C.c_void_p if letter == 'p' else C.c_int16 for letter in SIGNATURES[command]]

        def routine(*args):
            words = [command]
            for letter, value in zip(SIGNATURES[command], args):
                words.append(command == 0x64 or self.name_host(value) if letter == 'p' else value)
            if command == 0x64:
                words[-1] = 'divisor' if args[1] == C.cast(self.host.lib.timer_get_divisor, C.c_void_p).value else '?'
                self.heard.append(tuple(words))
                return C.addressof(self.host_info) if self.info else None
            self.heard.append(tuple(words))
            return signed(self.answer(command, self.heard) & 0xffff)
        f = C.CFUNCTYPE(result, *kinds)(routine)
        self.keep.append(f)
        return f

    def dos_routine(self, cs, ip):
        command = self.places.get(ip) or self.places[ip + 2]
        words, at = [command], 0
        for letter in SIGNATURES[command]:
            if letter == 'p':
                words.append(command == 0x64 or self.name_dos(self.dos.arg(at), self.dos.arg(at + 1)))
                at += 2
            else:
                words.append(signed(self.dos.arg(at)))
                at += 1
        ax, dx = 0, 0
        if command == 0x64:
            seg, off = self.dos.symbol('_timer_get_divisor')
            words[-1] = 'divisor' if self.dos.arg32(1) == seg << 16 | off else '?'
            ax, dx = (16, cs) if self.info else (0, 0)
        self.said.append(tuple(words))
        if command != 0x64:
            ax = self.answer(command, self.said) & 0xffff
        self.dos.set_reg('ax', ax)
        self.dos.set_reg('dx', dx)


def drivers(path, runs=30, steps=120, seed=2):
    rng = random.Random(seed)
    count = {}
    every = [c for c, _, _ in COMMANDS] + list(OTHER)
    for run in range(runs):
        dos, host = Dos(), Host(path)
        dos.call('_timer_initialize')
        host.lib.timer_initialize()
        fakes = []
        for n in range(6):
            commands = rng.sample(every, rng.choice([len(every), 12, 3]))
            if n != 5 and 0x64 not in commands:
                commands.append(0x64)
            fakes.append(Fake(dos, host, commands, seg=dos.block(400), version=0xd4 if n == 1 else 0xd3,
                              rate=rng.choice([-1, 120, 60]), info=n != 2,
                              signature=b'Capy' if n == 3 else b'Copy'))
        for fake in fakes:
            fake.answer = lambda command, said, k=rng.randrange(65536): (k + command * 7 + len(said)) & 0xffff
        by_segment = {f.seg: f for f in fakes}
        dos.callback = lambda cs, ip: by_segment[cs].dos_routine(cs, ip)

        def step(name, letters, args):
            words, values = [], []
            for letter, value in zip(letters, args):
                if letter == 'p':
                    words += [value & 0xffff, value >> 16]
                    values.append(C.c_void_p(value))
                else:
                    words.append(value & 0xffff)
                    values.append(C.c_int16(value))
            got = dos.call('_' + name, *words)[0]
            routine = host.lib[name]
            routine.restype = C.c_int16
            back = routine(*values)
            return signed(got), back
        for _ in range(steps):
            what = rng.random()
            slot = rng.choice([0, 0, 1, 1, 2, 3, 4, 5, 15, 16, -1])
            if what < .2:
                fake = rng.choice(fakes)
                name = 'audio_driver_register'
                got = signed(dos.call('_' + name, 0, fake.seg)[0])
                host.lib[name].restype = C.c_int16
                back = host.lib[name](C.byref(fake.host_image))
                assert got == back, (name, got, back)
            elif what < .25:
                name = 'audio_driver_unregister'
                step(name, 'h', [slot])
            elif what < .4:
                name = 'audio_driver_initialize'
                table = dos.read(dos.audio, 0x132 + 4 * slot, 4) if 0 <= slot < 16 else bytes(4)
                seg = struct.unpack('<HH', table)[1]
                if 0 <= slot < 16 and (seg not in by_segment or not by_segment[seg].info or
                                       0x64 not in by_segment[seg].places.values()):
                    continue        # DOS reads a description at 0000:0000
                step(name, 'hhhhh', [slot] + [rng.randrange(-9, 999) for _ in range(4)])
            elif what < .5:
                name = 'audio_driver_stop'
                step(name, 'hp', [slot, rng.randrange(1 << 32)])
            elif what < .51:
                name = 'audio_engine_shutdown'
                step(name, 'p', [rng.randrange(1 << 32)])
            elif what < .6:
                name = 'timer_irq'
                if not dos.timer_installed():
                    continue
                dos.interrupt(8)
                host.lib.timer_irq()
            else:
                command, name, letters = rng.choice(COMMANDS)
                args = [slot] + [rng.randrange(1 << 32) if letter == 'p' else rng.randrange(-32768, 32768)
                                 for letter in letters[1:]]
                got, back = step(name, letters, args)
                assert command in VOID or got == back, (name, args, got, back)
            for fake in fakes:
                assert fake.said == fake.heard, (name, fake.said[-3:], fake.heard[-3:])
            tables = struct.unpack('<16I', dos.read(dos.audio, 0x132, 64))
            tables = [next((n for n, f in enumerate(fakes) if f.seg == t >> 16), None) for t in tables]
            hosts = [next((n for n, f in enumerate(fakes) if C.addressof(f.rows) == t), None)
                     for t in host.at('driver_tables', C.c_void_p * 16)]
            assert tables == hosts, (name, tables, hosts)
            for at, symbol in ((0x172, 'driver_timers'), (0x192, 'driver_ready')):
                assert struct.unpack('<16h', dos.read(dos.audio, at, 32)) == tuple(host.at(symbol, C.c_int16 * 16)), (
                    name, symbol)
            assert struct.unpack('<17H', dos.read(dos.audio, 0x78, 34)) == tuple(
                host.at('timer_states', C.c_uint16 * 17)), name
            assert dos.ports() == host.ports(), name
            count[name] = count.get(name, 0) + 1
        count['commands sent'] = count.get('commands sent', 0) + sum(len(f.said) for f in fakes)
    return count


def rejected(label, change, check):
    """The check must fail on a changed copy of audiodrv.c."""
    text = (SOUND / 'audiodrv.c').read_text()
    assert text.count(change[0]) == 1, label
    changed = SOUND.parent / 'sound'
    import tempfile
    with tempfile.TemporaryDirectory(prefix='port-sound-change-') as folder:
        from pathlib import Path
        source = Path(folder) / 'audiodrv.c'
        source.write_text(text.replace(*change))
        path = build('changed-' + label.replace(' ', '-'), ['-I', str(changed)],
                     [source, 'sbdig.c', 'alfxdrv.c', 'sounddrv.c'])
        try:
            check(path)
        except AssertionError:
            print('  rejected: %s' % label)
            return
    raise SystemExit('NOT REJECTED: ' + label)


def report(title, count):
    print(title)
    for name in sorted(count):
        print('  %-28s %6d cases equal' % (name.lstrip('_'), count[name]))


def main():
    path = build('audiodrv')
    report('timers', timers(path))
    report('driver slots and commands', drivers(path))
    print('changed copies')
    rejected('due when longer than', ('elapsed >= timer_periods[slot]', 'elapsed > timer_periods[slot]'),
             lambda p: timers(p, runs=8))
    rejected('no restart after a change', ('    timer_current = 0xffff;\n    tick_period = shortest;',
                                           '    tick_period = shortest;'), lambda p: timers(p, runs=8))
    rejected('divisor', ('10000 / 8380', '10000 / 8381'), lambda p: timers(p, runs=4))
    rejected('command number', ('SEND(void, COMMAND_PLAY_STOP', 'SEND(void, COMMAND_PLAY_START'),
             lambda p: drivers(p, runs=8))
    rejected('argument order', ('(handle, high, low, record)', '(handle, low, high, record)'),
             lambda p: drivers(p, runs=8))
    print('audiodrv_check: passed')


if __name__ == '__main__':
    sys.exit(main())
