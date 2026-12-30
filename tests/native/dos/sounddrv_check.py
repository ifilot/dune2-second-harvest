"""Compare src/native/dos/sound with the original sounddrv.c and audiodrv.asm
together with the real drivers of SOUND.PAK, ALFX.DRV and SBDIG.ADV, all run
under the 8086 emulator with a model of the timer, the OPL ports and the
Sound Blaster (audiodrv_machine.py).

After each call: the result, the three driver records, all variables of
sounddrv.c, the timers, the state of the drivers, the ordered calls to the
file and memory routines, and the ordered output with its time: every
register write of the FM chip, every sample with its bytes and rate, every
stop. At the end also the bytes of the banks.

  python3 tests/native/dos/sounddrv_check.py"""
import ctypes as C
import random
import struct
import sys
import tempfile
from pathlib import Path

import slots
from audiodrv_check import Fake, signed
from audiodrv_machine import ROOT, SOUND, Dos, Host, build, game_files

FILES = game_files()


class HostState(C.Structure):
    _fields_ = [('handle', C.c_int16), ('name', C.c_char_p), ('tag', C.c_char * 4), ('identifier', C.c_char * 4),
                ('entry', C.c_void_p), ('auxiliary', C.c_void_p), ('bank', C.c_void_p), ('bank_name', C.c_void_p),
                ('bank_index', C.c_void_p), ('bank_owned', C.c_int16), ('timer', C.c_int16), ('size', C.c_uint32)]


class HostSlot(C.Structure):
    _fields_ = [('handle', C.c_int16), ('buffer', C.c_void_p)]


VARIABLES = ['driver_choice_flags_a', 'driver_slot_index', 'driver_choice_flags_b', 'driver_sequence_b',
             'driver_locked_channel', 'driver_priority', 'driver_timer', 'driver_callback_sequence',
             'effects_enabled', 'music_enabled', 'driver_selected_effects', 'driver_selected_music',
             'driver_selected_sample']
STATICS = {'driver_callback_priority': 0x8f42, 'driver_callback_attenuation': 0x8f40}


def host_number(pointer):
    if not pointer:
        return 0
    return min(C.c_uint32.from_address(pointer - 16).value, 1000)


class Pair:
    """The original and the host program with the same files."""

    def __init__(self, path, files=None):
        files = dict(files or FILES)
        self.dos, self.host = Dos(files), Host(path)
        for name, data in files.items():
            self.host.file_add(name, data)
        self.host.lib.stub_bios()
        self.waiting = self.host.at('stub_waiting', C.c_int)
        for name in ('effects_enabled', 'music_enabled'):
            self.dos.set_word(self.dos.dgroup, self.dos.symbol('_' + name)[1], 1)
        self.count = {}
        self.totals = {'opl': 0, 'sample': 0, 'stop': 0}
        self.fake = None

    # What a far pointer or a host pointer means to both.
    def dos_pointer(self, off, seg):
        return self.dos.number(off, seg)

    def record(self, name):
        d = self.dos
        off = d.symbol('_' + name)[1]
        raw = d.read(d.dgroup, off, 38)
        handle, name_at, name_seg = struct.unpack_from('<hHH', raw)
        text = d.read(name_seg, name_at, 14).split(b'\0')[0] if name_at | name_seg else None
        pointers = [d.number(*struct.unpack_from('<HH', raw, at)) for at in (0x0e, 0x12, 0x16, 0x1a, 0x1e)]
        owned, timer = struct.unpack_from('<hh', raw, 0x22)
        dos = (handle, text, raw[6:10].split(b'\0')[0], raw[10:14].split(b'\0')[0], *pointers, owned, timer)
        h = self.host.at(name, HostState)
        host = (h.handle, h.name, h.tag, h.identifier, *map(host_number, (
            h.entry, h.auxiliary, h.bank, h.bank_name, h.bank_index)), h.bank_owned, h.timer)
        return dos, host

    def compare(self, what):
        d, h = self.dos, self.host
        for name in ('driver_state_a', 'driver_state_b', 'driver_state_sample'):
            dos, host = self.record(name)
            assert dos == host, (what, name, dos, host)
        at = d.symbol('_driver_slots')[1]
        for n, slot in enumerate(h.at('driver_slots', HostSlot * 4)):
            handle, off, seg = struct.unpack('<hHH', d.read(d.dgroup, at + 6 * n, 6))
            assert (handle, d.number(off, seg)) == (slot.handle, host_number(slot.buffer)), (what, 'slot', n)
        for name in VARIABLES:
            dos = signed(d.word(d.dgroup, d.symbol('_' + name)[1]))
            assert dos == h.at(name, C.c_int16).value, (what, name, dos, h.at(name, C.c_int16).value)
        for name, off in STATICS.items():
            assert signed(d.word(d.dgroup, off)) == h.at(name, C.c_int16).value, (what, name)
        assert d.ticks() == h.at('clock_ticks', C.c_uint32).value, (what, 'clock_ticks')
        assert d.now == h.at('timer_clock', C.c_uint64).value, (what, 'clock')
        assert struct.unpack('<17H', d.read(d.audio, 0x78, 34)) == tuple(h.at('timer_states', C.c_uint16 * 17)), what
        assert struct.unpack('<17I', d.read(d.audio, 0x9a, 68)) == tuple(h.at('timer_elapsed', C.c_uint32 * 17)), what
        log = d.log(), h.log()
        assert log[0] == log[1], (what, log)
        self.compare_events(what)
        if self.record('driver_state_b')[0][1] == b'ALFX.DRV' or self.record('driver_state_a')[0][1] == b'ALFX.DRV':
            # All data of the driver, with the segment of a bank as it is on
            # the host: at 3A0h, and at +5 of each of the ten channels.
            dos = bytearray(d.read(d.alfx_image, 0, 0x6bd))
            for at in (0x3a0, *range(0x3d6 + 5, 0x3d6 + 10 * 69, 69)):
                if dos[at:at + 2] in (b'\x00\x50', b'\x00\x54'):
                    dos[at:at + 2] = b'\x00\x20'
            host = bytes(h.at('alfx', C.c_uint8 * 0x6bd))
            assert dos == host, (what, 'ALFX data', [hex(i) for i in range(0x6bd) if dos[i] != host[i]][:20])
        if self.record('driver_state_sample')[0][1] == b'SBDIG.ADV':
            assert d.word(d.sb_image, 0x14c) == h.at('play_state', C.c_int16).value & 0xffff, (what, 'play_state')

    def compare_events(self, what):
        dos, host = self.dos.events(), self.host.events()
        assert dos == host, (what, len(dos), len(host), next(
            ((n, a, b) for n, (a, b) in enumerate(zip(dos, host)) if a != b), (dos[-2:], host[-2:])))
        for kind, name in enumerate(self.totals):
            self.totals[name] += sum(e[1] == kind for e in dos)

    # Calls. Letters: h word, l long, p pointer given as (dos segment, host).
    def call(self, name, letters='', *args, void=False, waiting=1):
        words, values = [], []
        for letter, value in zip(letters, args):
            if letter == 'h':
                words.append(value & 0xffff)
                values.append(C.c_int16(value))
            elif letter == 'l':
                words += [value & 0xffff, value >> 16 & 0xffff]
                values.append(C.c_int32(value))
            elif letter == 's' and value is not None:
                self.dos.write(self.dos.small, 0x20, value.encode() + b'\0')
                words += [0x20, self.dos.small]
                values.append(C.c_char_p(value.encode()))
            else:
                words += [0, value[0] if value else 0]
                values.append(C.c_void_p(value[1] if value else None))
        ax, dx = self.dos.call('_' + name, *words)
        self.waiting.value = waiting
        long = name.startswith('driver_bank_load')
        function = self.host.lib[name]
        function.restype = C.c_int32 if long else C.c_void_p if name == 'driver_sample_load' else C.c_int16
        back = function(*values)
        self.waiting.value = 0
        if name == 'driver_sample_load':
            assert self.dos.number(ax, dx) == host_number(back), (name, args)
            result = (dx, back)
        else:
            result = ax | dx << 16 if long else signed(ax)
            assert void or result == back, (name, args, result, back)
        self.compare((name, *args))
        self.count[name] = self.count.get(name, 0) + 1
        return result

    def tick(self):
        if not self.dos.timer_installed():
            assert not self.host.at('timer_irq_installed', C.c_int16).value
            return
        self.dos.tick()
        self.host.lib.timer_interrupt()
        self.compare('tick')
        self.count['timer interrupts'] = self.count.get('timer interrupts', 0) + 1

    def buffer(self, size, extended=False):
        self.host.lib.stub_block.restype = C.c_void_p
        return self.dos.block(size, extended), self.host.lib.stub_block(size, int(extended))


def usable(bank):
    """The numbers of a bank that start something; not those of channel 232."""
    data = bank[120:]
    out = []
    for n in range(120):
        if bank[n] != 255:
            at = struct.unpack_from('<H', data, 2 * bank[n])[0]
            if at >= len(data) or data[at] <= 9:
                out.append(n)
    return out


def session(path, choices, steps, seed):
    """A random session with the real drivers."""
    rng = random.Random(seed)
    p = Pair(path)
    p.call('driver_initialize', 'hhh', *choices, waiting=0)
    size = 30000
    sample = p.buffer(size)
    extended = p.buffer(size, True)
    voices = [n for n in FILES if n.endswith('.VOC')]
    number = [0]

    def select(n):
        number[0] = n
        p.call('driver_stop_b', void=True)
        p.call('driver_sample_play', 'p', None, void=True, waiting=0)
        for name in (None, 'dune%d' % n):
            for side in 'ba':
                p.call('driver_bank_load_' + side, 'spl', name, None, 0)
    select(rng.randrange(21))
    for _ in range(steps):
        what = rng.random()
        bank = usable(FILES['DUNE%d.ADL' % number[0]])
        if what < .30:
            for _ in range(rng.choice([1, 1, 2, 5, 40])):
                p.tick()
        elif what < .50:
            p.call('driver_sequence_volume', 'hh', rng.choice(bank + [-1, 120, 119]),
                   rng.choice([255, 255, 52, 0, rng.randrange(256)]), void=True)
        elif what < .60:
            music = [n for n in bank if n < 10]
            p.call('driver_sequence_b_volume', 'hh', rng.choice(music), rng.choice([255, 255, 100]), void=True)
        elif what < .62:
            select(rng.randrange(21))
        elif what < .64:
            n = rng.randrange(21)       # one side alone, then the other has the old bank
            p.call('driver_bank_load_' + rng.choice('ab'), 'spl', 'dune%d' % n, None, 0)
            select(n)
        elif what < .74:
            name = rng.choice(voices)
            where = rng.choice([sample, sample, extended])
            if p.call('driver_sample_load', 'spl', name, where, size, waiting=0)[1] or choices[2]:
                p.call('driver_sample_priority', 'phh', where, rng.choice([9, 10, 15, 20, 255, 300]),
                       rng.randrange(256), void=True, waiting=0)
        elif what < .86:
            p.call(rng.choice(['driver_sample_active', 'driver_sequence_active_b', 'driver_query_b']), waiting=0)
        elif what < .92:
            name = rng.choice(['driver_stop_a', 'driver_stop_b', 'driver_fade_a', 'driver_fade_b',
                               'driver_sample_stop'])
            # driver_sample_stop asks for the state once, no loop: no wait.
            p.call(name, void=True, waiting=name != 'driver_sample_stop')
        elif what < .96:
            p.call(rng.choice(['driver_enable_a', 'driver_enable_b']), 'h', rng.choice([0, 1, 1]))
        else:
            p.call('driver_sequence_play', 'h', rng.choice(bank), void=True)
    if choices[0] or choices[1]:
        side = 'driver_state_a' if choices[0] else 'driver_state_b'
        seg = struct.unpack('<HH', p.dos.read(p.dos.dgroup, p.dos.symbol('_' + side)[1] + 0x16, 4))[1]
        length = len(FILES['DUNE%d.ADL' % number[0]]) - 120
        bank = p.host.at(side, HostState).bank
        assert p.dos.read(seg, 0, length) == C.string_at(bank, length), 'bank'
        assert not p.host.at('live_bank', C.c_void_p).value in (None, 0)
    p.call('driver_shutdown', void=True)
    assert p.dos.bios_ticks == p.host.at('stub_bios_ticks', C.c_int).value
    return p


def real(path, seed, steps=220):
    count = {}
    for number, choices in enumerate(((1, 1, 1), (1, 1, 1), (1, 0, 0), (0, 1, 1), (0, 0, 1), (0, 0, 0))):
        p = session(path, choices, steps if choices[0] or choices[1] else 60,
                    seed * 100 + (24 if seed or number else 0) + sum(choices))
        for name, n in [*p.count.items(), *p.totals.items()]:
            count[name] = count.get(name, 0) + n
    return count


def every_sequence(path, n, ticks=120):
    """Each entry of a bank through driver_sequence_volume."""
    p = Pair(path)
    p.call('driver_initialize', 'hhh', 1, 1, 0, waiting=0)
    for side in 'ba':
        p.call('driver_bank_load_' + side, 'spl', 'DUNE%d' % n, None, 0)
    for entry in usable(FILES['DUNE%d.ADL' % n]):
        p.call('driver_sequence_volume', 'hh', entry, 200, void=True)
        for _ in range(ticks):
            p.tick()
    return {**p.count, **p.totals}


def every_voice(path):
    """Each VOC file to its end."""
    p = Pair(path)
    p.call('driver_initialize', 'hhh', 0, 0, 1, waiting=0)
    sample = p.buffer(30000)
    for name in sorted(FILES):
        if name.endswith('.VOC'):
            p.call('driver_sample_load', 'spl', name, sample, 30000, waiting=0)
            p.call('driver_sample_play', 'p', sample, void=True, waiting=0)
            turns = 0
            while p.call('driver_sample_active', waiting=0):
                p.tick()
                turns += 1
                assert turns < 2000, name
    return {**p.count, **p.totals}


def engine(path, runs=12, steps=150, seed=5):
    """The paths of sounddrv.c for an engine driver, with a fake one under
    the name MT32MPU.ADV and a timbre file made up for it."""
    rng = random.Random(seed)
    count = {}
    for run in range(runs):
        records = [(rng.randrange(0, 127), rng.randrange(0, 127), rng.randrange(3, 60)) for _ in range(6)]
        directory, body = b'', b''
        for low, high, length in records:
            directory += struct.pack('<bbl', low, high, 6 * 7 + len(body))
            body += struct.pack('<H', length) + bytes(rng.randrange(256) for _ in range(length - 2))
        directory += struct.pack('<bbl', 0, -1, 0)
        files = {n: d for n, d in FILES.items() if n.startswith('DUNE1') and len(n) == 9}
        files['DUNE1.XMI'], files['DUNE2.XMI'], files['DUNE3.C55'] = b'x' * 900, b'y' * 700, b'z' * 40
        files['SBDIG.ADV'] = FILES['SBDIG.ADV']
        if run % 3 != 2:
            files[rng.choice(['DUNE1.ABC', 'DEFAULT.ABC'])] = directory + body
        commands = [0x64, 0x65, 0x66, 0x68, 0x96, 0x97, 0x98, 0x99, 0x9a, 0x9b, 0x9c, 0xaa, 0xab, 0xae, 0xb1]
        rate = rng.choice([-1, 120])
        if rate > 0:
            commands.append(0x67)
        probe = Dos()
        text = Fake(probe, Host(path), commands, rate=rate).image
        files['MT32MPU.ADV'] = text
        p = Pair(path, files)
        fake = Fake(p.dos, p.host, commands, rate=rate)
        fake.name_dos = p.dos.number
        fake.name_host = host_number
        requests = {}

        def answer(command, said, requests=requests, fail=run % 6 == 5, records=records):
            if command == 0x65:
                return 0 if fail else 1
            if command == 0x96:
                return 120
            if command == 0x99:
                return 0 if len(records[0:run % 2]) else 300
            if command == 0x97:
                return 3 + sum(s[0] == 0x97 for s in said) % 9
            if command == 0x9b:
                n = sum(s[0] == 0x9b for s in said)
                low, high, _ = records[n * 5 % 6]
                return 0xffff if n % 3 == 0 else 0x5511 if n % 11 == 0 else high << 8 | low
            if command == 0xae:
                return len(said) % 3
            return 0
        fake.answer = answer
        p.dos.callback = fake.dos_routine
        p.host.at('stub_engine_name', C.c_char_p).value = b'MT32MPU.ADV'
        p.host.at('stub_engine', C.c_void_p).value = C.addressof(fake.rows)
        choices = rng.choice([(6, 6, 0), (6, 6, 1), (0, 6, 0), (6, 0, 0), (1, 6, 0), (7, 7, 0)])
        if choices[0] == 1:
            files['ALFX.DRV'] = FILES['ALFX.DRV']
            p.dos.files['ALFX.DRV'] = FILES['ALFX.DRV']
            p.host.file_add('ALFX.DRV', FILES['ALFX.DRV'])

        def call(*args, **more):
            result = p.call(*args, **more)
            assert fake.said == fake.heard, (args, fake.said[-4:], fake.heard[-4:])
            return result
        call('driver_initialize', 'hhh', *choices, waiting=0)
        for step in range(steps):
            what = rng.random()
            name = rng.choice(['dune1', 'dune2', 'dune3', 'dune4', r'c:\x\dune1.xyz', None])
            if what < .15:
                call('driver_bank_load_' + rng.choice('ab'), 'spl', name, None, 0)
            elif what < .4:
                call('driver_sequence_volume', 'hh', rng.randrange(-1, 121), rng.randrange(256), void=True)
            elif what < .6:
                call('driver_sequence_b_volume', 'hh', rng.randrange(-1, 122 if choices[1] == 6 else 120),
                     rng.randrange(256), void=True)
            elif what < .75:
                p.tick()
                assert fake.said == fake.heard
            elif what < .8:
                p.dos.free_bytes = p.host.at('stub_free', C.c_int32).value = rng.choice([500, 500000, 500000])
            elif what < .85:
                call(rng.choice(['driver_enable_a', 'driver_enable_b']), 'h', rng.choice([0, 1, 1]))
            elif what < .9:
                call('driver_sequence_active_b', waiting=0)
            else:
                call(rng.choice(['driver_stop_a', 'driver_stop_b', 'driver_fade_a', 'driver_fade_b']), void=True)
        call('driver_shutdown', void=True)
        for name, n in [*p.count.items(), ('commands sent', len(fake.said))]:
            count[name] = count.get(name, 0) + n
    return count


def names(path):
    """file_base_name against fnsplit of the Borland library."""
    host, dos = Host(path), Dos()
    split = host.static('file_base_name', None, C.c_char_p, C.c_char_p)
    rng = random.Random(3)
    out = dos.block(300)
    cases = ['dune1', 'DUNE17', r'c:\x\dune1.xyz', 'a.b.c', 'averylongname.ext', 'x:y', '', r'a.b\c', 'a/b.c',
             'd/', 'dune.', r'..\x', 'averylongname']
    for _ in range(500):
        part = lambda: rng.choice(['ab', 'DUNE1', 'x' * rng.randrange(1, 12)])   # noqa: E731
        cases.append(rng.choice(['', 'c:', 'c:\\', '\\']) + ''.join(part() + rng.choice('/\\') for _ in range(
            rng.randrange(3))) + part() + rng.choice(['', '.', '.xmi', '.a.b']))
    for text in cases:
        dos.write(dos.small, 0x20, text.encode() + b'\0')
        dos.call('_fnsplit', 0x20, dos.small, 0, 0, 0, 0, 0, out, 0, 0)
        found = C.create_string_buffer(300)
        split(text.encode(), found)
        want = dos.read(out, 0, 20).split(b'\0')[0]
        assert found.value == want, (text, want, found.value)
    return {'file_base_name': len(cases)}


def nothing(path):
    """driver_initialize with drivers that the host does not have: every
    choice becomes 0, the clock runs, and no routine does anything."""
    for choices in ((2, 2, 2), (4, 4, 3), (5, 6, 4), (13, 8, 5), (7, 3, 6)):
        host = Host(path)
        for name, data in FILES.items():
            host.file_add(name, data)
        assert host.lib.driver_initialize(*choices) == 1
        for name in ('driver_selected_effects', 'driver_selected_music', 'driver_selected_sample'):
            assert host.at(name, C.c_int16).value == 0, (choices, name)
        for _ in range(600):
            host.lib.timer_interrupt()
        assert host.at('clock_ticks', C.c_uint32).value in (599, 600), host.at('clock_ticks', C.c_uint32).value
        host.lib.driver_bank_load_a(b'dune1', None, 0)
        host.lib.driver_sequence_play(20)
        host.lib.driver_sequence_b_play(2)
        host.lib.driver_sample_play(None)
        host.lib.driver_sample_active.restype = host.lib.driver_sequence_active_b.restype = C.c_int16
        assert host.lib.driver_sample_active() == 0 and host.lib.driver_sequence_active_b() == 0
        host.lib.driver_shutdown()
        assert host.events() == [] and host.at('stub_blocks', C.c_int).value == 0
    return {'choices without a host driver': 5}


def report(title, count):
    print(title)
    for name in sorted(count):
        print('  %-28s %7d cases equal' % (name, count[name]))


def reject(label, source, change, check):
    text = (SOUND / source).read_text()
    assert text.count(change[0]) == 1, (label, text.count(change[0]))
    with tempfile.TemporaryDirectory(prefix='port-sound-change-') as folder:
        changed = Path(folder) / source
        changed.write_text(text.replace(*change))
        sources = [changed if s == source else s for s in ('audiodrv.c', 'sbdig.c', 'alfxdrv.c', 'sounddrv.c')]
        path = build('changed-' + label.replace(' ', '-'), ['-I', str(SOUND)], sources)
        try:
            check(path)
        except AssertionError:
            print('  rejected: %s' % label)
            return
    raise SystemExit('NOT REJECTED: ' + label)


def main():
    path = build('sounddrv')
    whole = [('names', [(names, path)]), ('no driver', [(nothing, path)]),
             ('sounddrv.c with a fake engine driver', [(engine, path)]),
             ('every VOC file, SBDIG.ADV', [(every_voice, path)]),
             ('every entry of the 21 ADL banks, ALFX.DRV', [(every_sequence, path, n) for n in range(21)]),
             ('random sessions, ALFX.DRV and SBDIG.ADV', [(real, path, seed) for seed in range(6)])]

    def one(p):
        session(p, (1, 1, 1), 220, 1)
        session(p, (1, 1, 1), 220, 2)
    changed = []

    def rejected(*change):
        changed.append((reject, *change))
    rejected('attenuation', 'sounddrv.c', ('0x3f - (scaled >> 8), 3', '0x3e - (scaled >> 8), 3'), one)
    rejected('bytes not put back', 'sounddrv.c', ('driver_callback_priority, 1);', 'driver_callback_priority + 1, 1);'),
             one)
    rejected('priority', 'sounddrv.c', ('priority < driver_priority', 'priority <= driver_priority'), one)
    rejected('service rate', 'sounddrv.c', ('{"ALFX.DRV", "ADL", 72, 0},        /*  1 */\n    {"PCSOUND.DRV", "PCS", '
             '292, 0},    /*  2 */\n    {"PCSOUND.DRV", "PCS", 292, 1},    /*  3 */\n    {"PCSPKR.ADV", "PCS", 0, 0},'
             '       /*  4 */\n    {"TANDY.ADV", "TAN", 0, 0},        /*  5 */\n    {"MT32MPU.ADV", "XMI", 0, 0},      '
             '/*  6 */\n    {"MT32MPU.ADV", "C55", 0, 0},      /*  7 */\n    {"ADLIB.ADV", "ADL", 0, 0},        /*  8 '
             '*/\n    {"ADLIBG.ADV", "ADL", 0, 0},       /*  9 */\n    {"PASFM.ADV", "ADL", 0, 0},        /* 10 */\n   '
             ' {"SBFM.ADV", "ADL", 0, 0},         /* 11 */\n    {"SBP1FM.ADV", "ADL", 0, 0},       /* 12 */\n    '
             '{"SBP2FM.ADV", "ADL", 0, 0}        /* 13 */\n};\n\n/* [1B3C:0F3D]', '{"ALFX.DRV", "ADL", 73, 0},\n};\n\n'
             '/* [1B3C:0F3D]'), one)
    rejected('length of the pause', 'sbdig.c', ('word_at(voc_block + 4) + 1,', 'word_at(voc_block + 4) / 2,'),
             every_voice)
    rejected('sample length', 'sbdig.c', ('output_sample(start, voc_block + 6, block_length(voc_block) - 2,',
                                          'output_sample(start, voc_block + 6, block_length(voc_block) - 3,'),
             every_voice)
    # one: it holds for the unchanged sources. Each part has two machines of its own.
    results = iter(slots.each([part for _, parts in whole for part in parts] + [(one, path)] + changed))
    for title, parts in whole:
        count = {}
        for _ in parts:
            for name, n in next(results).items():
                count[name] = count.get(name, 0) + n
        report(title, count)
    print('sounddrv_check: passed')


if __name__ == '__main__':
    sys.exit(main())
