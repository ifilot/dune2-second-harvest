#!/usr/bin/env python3
"""Functions that wait for input or the clock, on both sides with one script
of events and one clock.

  python3 tests/native/dos/function_diff_flow.py [--build] [-n N] [name ...]

The states are the screen states of function_diff_screen.py. Neither side has
a timer or a keyboard. The clock ticks

  - at every read of clock_ticks, clock_ui_ticks, clock_game_ticks,
    clock_countdown, mouse_x or mouse_y: on the DOS side a read hook of the
    emulator, on the host the host_service() that the translator puts in front
    of each such read;
  - at every call of an input function, which are stubs on both sides.

So both sides see the same ticks at the same places of the source. Event k of
the script is due at tick (k + 1) * PERIOD; a wait for a key moves the clock
there. The script is a row of keys and mouse clicks drawn from the case's
seed, and behind it Escape and Enter in turn without end. A script that does
not end a function within CAP ticks stops the case.

Also stubbed on both sides (a row of one of these is refused): the sound
drivers, the drawing of the pointer, the copies to and from extended memory, the file functions (over the
game's archives, what is written is kept), the heap (memory_allocate hands out
slots of an arena that is not compared) and the retrace and fade routines of
the library. The input, file, heap and retrace code of the library is
therefore not what is compared here; its own checks do that."""
import argparse
import bisect
import ctypes
import fractions
import json
import os
import random
import signal
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import function_diff as diff  # noqa: E402
import function_diff_core as core  # noqa: E402
import function_diff_real as real  # noqa: E402
import function_diff_table as tables  # noqa: E402
import function_diff_window as window  # noqa: E402
import function_diff_world as world  # noqa: E402

PERIOD = 7              # ticks from one event of the script to the next
CAP = 6000              # ticks of a case
EVENTS = 12             # keys of the script in front of Escape and Enter
CLOCKS = ('clock_ticks', 'clock_ui_ticks', 'clock_game_ticks', 'clock_countdown', 'mouse_x', 'mouse_y')
ARENA, ARENA_BYTES = 0x54000, 0xc000    # DOS linear; free below the overlays
SLOT = 0x400
# key numbers of gui.h
ENTER, ESCAPE, SPACE, UP, DOWN, LEFT, RIGHT, MOUSE_LEFT = 0x2b, 0x6e, 0x3d, 0x53, 0x54, 0x4f, 0x59, 0x41
RELEASED = 0x800
KEYS = (ENTER, ESCAPE, SPACE, UP, DOWN, LEFT, RIGHT, MOUSE_LEFT, MOUSE_LEFT, 0x10, 0x0f, 0x1f, 0x20, 0x30, 2, 3)


class Script:
    """The events and the clock of the two sides."""

    def __init__(self, sides):
        self.sides = sides
        self.begin('0')
        self.ascii = {}         # key number -> its character, as the library has it
        translate = sides.lib.input_translate
        translate.argtypes, translate.restype = [ctypes.c_int16], ctypes.c_uint16
        for key in set(KEYS + window.KEYS) | {ENTER, ESCAPE, MOUSE_LEFT | RELEASED}:
            self.ascii[key] = translate(key) & 0xff

    def begin(self, seed, places=()):
        """places: of the buttons of a window; the script is then of clicks on
        them and of the keys the window knows."""
        rng = random.Random('script ' + seed)
        self.events = [(rng.choice(KEYS), rng.randrange(0, 320), rng.randrange(0, 200)) for _ in range(EVENTS)]
        if places:
            self.events = []
            while len(self.events) < 2 * EVENTS:
                x, y = rng.choice(places)
                self.events += [(MOUSE_LEFT, x, y), (MOUSE_LEFT | RELEASED, x, y)] if rng.random() < 0.7 else \
                    [(rng.choice(window.KEYS), x, y)]
        self.tick = [0, 0]
        self.taken = [0, 0]
        self.held = [0, 0]      # the left button is down
        self.used = [0, 0]      # slots of the arena
        self.pool = [{}, {}]    # pool address -> what was copied there
        self.open = [{}, {}]    # handle -> [name, position]
        self.written = [{}, {}]

    # -- variables ------------------------------------------------------------

    def get(self, side, name, size):
        if side:
            data = ctypes.string_at(self.sides.base + self.sides.symbols[name][0], size)
        else:
            data = self.sides.dos_bytes(self.sides.public[name], size)
        return int.from_bytes(data, 'little')

    def put(self, side, name, size, value):
        data = (value & (1 << 8 * size) - 1).to_bytes(size, 'little')
        if side:
            ctypes.memmove(self.sides.base + self.sides.symbols[name][0], data, size)
        else:
            self.sides.m.uc.mem_write(self.sides.public[name], data)

    # -- the clock ------------------------------------------------------------

    def step(self, side):
        self.tick[side] += 1
        if self.tick[side] > CAP:
            if side:        # no way out of a callback: end the child
                os.kill(os.getpid(), signal.SIGKILL)
            self.sides.m.error = RuntimeError('the script did not end it')
            self.sides.m.uc.emu_stop()
            return
        flags = self.get(side, 'clock_flags', 2)
        for name, wanted in (('clock_ui_ticks', flags & 1), ('clock_game_ticks', flags & 2), ('clock_ticks', 1)):
            if wanted:
                self.put(side, name, 4, self.get(side, name, 4) + 1)
        countdown = self.get(side, 'clock_countdown', 4)
        if countdown:
            self.put(side, 'clock_countdown', 4, countdown - 1)

    # -- events ---------------------------------------------------------------

    def fallback(self, k):
        """The events behind the random ones: Escape, Enter, and a press and a
        release of the button at places that move over the screen."""
        round_, step = divmod(k - len(self.events), 8)
        if step in (0, 4):
            return ESCAPE, 160, 100
        if step in (2, 6):
            return ENTER, 160, 100
        place = round_ * 2 + (step > 4)
        x, y = 20 + place * 67 % 290, 12 + place * 43 % 180
        return (MOUSE_LEFT if step in (1, 5) else MOUSE_LEFT | RELEASED), x, y

    def event(self, side):
        """(key number, x, y) of the next event and the tick it is due."""
        k = self.taken[side]
        if k < len(self.events):
            return self.events[k], (k + 1) * PERIOD
        return self.fallback(k), (k + 1) * PERIOD

    def due(self, side):
        event, when = self.event(side)
        return event if when <= self.tick[side] else None

    def take(self, side, wait=True):
        while wait and not self.due(side) and self.tick[side] <= CAP:
            self.step(side)
        key, x, y = self.event(side)[0]
        self.taken[side] += 1
        self.held[side] = int(key == MOUSE_LEFT)
        if key & 0xff == MOUSE_LEFT:
            for name, value in (('mouse_x', x), ('mouse_y', y), ('mouse_click_x', x), ('mouse_click_y', y)):
                self.put(side, name, 2, value)
        return key

    def ascii_poll(self, side):
        self.step(side)
        event = self.due(side)
        return self.ascii[event[0]] if event else 0

    def key_poll(self, side):
        self.step(side)
        event = self.due(side)
        return event[0] if event else 0

    def ready(self, side):
        self.step(side)
        return int(bool(self.due(side)))

    def key_read(self, side):
        return self.ascii[self.take(side)]

    def event_read(self, side):
        return self.take(side)

    def queue_reset(self, side):
        self.step(side)
        if self.due(side):
            self.taken[side] += 1

    def key_down(self, side, key):
        self.step(side)
        return self.held[side] if key & 0xff == MOUSE_LEFT else 0

    # -- the heap -------------------------------------------------------------

    def allocate(self, side, size, flags=0):
        slots = max(1, (size + SLOT - 1) // SLOT)
        at = self.used[side] * SLOT
        self.used[side] += slots
        if at + slots * SLOT > ARENA_BYTES:
            return 0
        if side:
            ctypes.memset(self.sides.memory + ARENA + at, 0, slots * SLOT)
            return self.sides.memory + ARENA + at
        self.sides.m.uc.mem_write(ARENA + at, bytes(slots * SLOT))
        return (ARENA + at >> 4) << 16

    # -- extended memory ------------------------------------------------------

    def pool_get(self, side, address, size):
        for start, data in self.pool[side].items():
            if start <= address < start + len(data):
                return bytes(data[address - start:address - start + size]).ljust(size, b'\0')
        return bytes(size)

    def pool_to(self, side, access, source, destination, size):
        """pool_copy_to: the original side has no XMS driver, so what goes into
        the pool is kept here, on both sides."""
        if size:
            self.pool[side][destination] = bytearray(access.read(source, size & 0xfffff))
        return 1

    def pool_from(self, side, access, source, destination, size):
        if size:
            access.write(destination, self.pool_get(side, source, size & 0xfffff))
        return 1

    def pool_between(self, side, access, source, destination, size):
        if size:
            self.pool[side][destination] = bytearray(self.pool_get(side, source, size & 0xfffff))
        return 1

    # -- files ----------------------------------------------------------------

    def content(self, side, name):
        if name in self.written[side]:
            return self.written[side][name]
        return self.files.files.get(name)

    def file_find(self, side, access, name):
        return int(self.content(side, access.string(name).upper()) is not None)

    def file_open(self, side, access, name, mode):
        name = access.string(name).upper()
        if mode & 2:        # for writing
            self.written[side].setdefault(name, b'')
        handle = 5 + len(self.open[side])
        self.open[side][handle] = [name, 0]
        return handle

    def file_read(self, side, access, handle, buffer, size):
        entry = self.open[side].get(handle)
        if not entry:
            return 0
        data = (self.content(side, entry[0]) or b'')[entry[1]:entry[1] + (size & 0xffffffff)]
        if data:
            access.write(buffer, data)
        entry[1] += len(data)
        return len(data)

    def file_write(self, side, access, handle, buffer, size):
        entry = self.open[side].get(handle)
        if not entry:
            return 0
        data = bytes(access.read(buffer, size & 0xffff)) if size else b''
        old = self.written[side].get(entry[0], b'')
        self.written[side][entry[0]] = old[:entry[1]].ljust(entry[1], b'\0') + data + old[entry[1] + len(data):]
        entry[1] += len(data)
        return len(data)

    def file_seek(self, side, handle, offset, whence):
        entry = self.open[side].get(handle)
        if not entry:
            return 0
        size = len(self.content(side, entry[0]) or b'')
        offset -= (offset & 0x80000000) << 1
        entry[1] = max(0, offset + (0, entry[1], size)[whence % 3])
        return entry[1]

    def file_size(self, side, handle):
        entry = self.open[side].get(handle)
        return len(self.content(side, entry[0]) or b'') if entry else 0

    def resource_read_file(self, side, access, name, buffer, size):
        data = (self.content(side, access.string(name).upper()) or b'')[:size & 0xffffffff]
        if data:
            access.write(buffer, data)
        return len(data)

    def resource_load(self, side, access, name, page):
        data = self.content(side, access.string(name).upper()) or b''
        address = self.allocate(side, len(data) + 1)
        if address and data:
            access.write(address if side else (address >> 16) * 16, data)
        return address

    def in_rect(self, side, left, top, right, bottom):
        """mouse_in_rect without the ticks of the reads of its DOS body."""
        left, top, right, bottom = [v - (v & 0x8000) * 2 for v in (left, top, right, bottom)]
        x, y = self.get(side, 'mouse_x', 2), self.get(side, 'mouse_y', 2)
        x, y = x - (x & 0x8000) * 2, y - (y & 0x8000) * 2
        return int(left <= x <= right and top <= y <= bottom)

    def watch_host(self):
        """host_service() on the host ticks when a translated function calls
        it: that is the call in front of a read. The library's own calls (the
        retrace loop, the mouse lock) have no counterpart on the DOS side."""
        path = self.sides.path
        text = subprocess.run(['nm', '-S', '-l', '--defined-only', str(path)], capture_output=True,
                              text=True, check=True).stdout
        base = self.address('clock_wait')
        spans = []
        for line in text.splitlines():
            part = line.split()
            if len(part) >= 5 and part[2] in 'tT':
                if part[3] == 'clock_wait':
                    base -= int(part[0], 16)
                if '/cm/' in part[4]:
                    spans.append((int(part[0], 16), int(part[0], 16) + int(part[1], 16)))
        spans.sort()
        starts = [a for a, _ in spans]

        def service(caller):
            at = caller - base
            k = bisect.bisect_right(starts, at) - 1
            if k >= 0 and at <= spans[k][1]:
                self.step(1)

        self.service = ctypes.CFUNCTYPE(None, ctypes.c_void_p)(service)
        # mov rdi,[rsp]; mov rax,callback; jmp rax
        code = (bytes.fromhex('488b3c2448b8')
                + ctypes.cast(self.service, ctypes.c_void_p).value.to_bytes(8, 'little') + bytes.fromhex('ffe0'))
        at = self.address('host_service')
        if ctypes.string_at(at, 4) == bytes.fromhex('f30f1efa'):
            at += 4
        ctypes.memmove(at, code, len(code))

    def address(self, name):
        return ctypes.cast(getattr(self.sides.lib, name), ctypes.c_void_p).value

    # -- planting -------------------------------------------------------------

    def stubs(self):
        out = []

        def add(name, function, raw=False, silent=False, host_only=False):
            stub = core.Stub(name, function, raw=raw)
            stub.sided, stub.silent, stub.host_only = True, silent, host_only
            out.append(stub)

        for name, function in (('input_ascii_poll', self.ascii_poll), ('input_key_poll', self.key_poll),
                               ('input_ready', self.ready), ('input_key_read', self.key_read),
                               ('input_event_read', self.event_read), ('input_event_raw', self.event_read),
                               ('input_queue_reset', self.queue_reset), ('input_key_down', self.key_down)):
            add(name, function)
        add('memory_allocate', self.allocate, silent=True)
        add('memory_release', lambda side, pointer: 0, silent=True)
        add('memory_largest_free', lambda side: 0x20000, silent=True)
        for name, function in (('file_find', self.file_find), ('file_open', self.file_open),
                               ('file_read', self.file_read), ('file_write', self.file_write),
                               ('resource_read_file', self.resource_read_file),
                               ('resource_load', self.resource_load)):
            add(name, function, raw=True)
        add('menu_disk_space', lambda side, needed: 1)      # INT 21h AH=36h
        # sound banks in extended memory, which the original side does not have
        for name in ('audio_voice_play', 'audio_voice_cached', 'audio_voice_pump', 'audio_voice_request'):
            if name in self.sides.functions:
                add(name, lambda side, *a: 0)
        add('pool_copy_to', self.pool_to, raw=True, silent=True)
        add('pool_copy_from', self.pool_from, raw=True, silent=True)
        add('pool_copy_between', self.pool_between, raw=True, silent=True)
        add('file_find_retry', self.file_find, raw=True)
        add('file_seek', self.file_seek)
        add('file_size', self.file_size)
        add('file_close', lambda side, handle: 0)
        for name in ('retrace_wait', 'retrace_wait_measured'):
            add(name, lambda side, *a: self.step(side), silent=True)
        for name in sorted(self.sides.functions):
            if name.startswith('driver_') and name in self.sides.public and hasattr(self.sides.lib, name):
                add(name, lambda side, *a: 0)
        add('host_service', lambda side: None, silent=True, host_only=True)
        # The charge for work (D5) ends in a jump to host_service, so it would
        # look like a call in front of a read; DOS has no such call.
        for name in ('dos_work_time', 'dos_pass_time'):
            add(name, lambda side, *a: None, silent=True, host_only=True)
        add('mouse_in_rect', self.in_rect, silent=True)
        # the pointer is not drawn: no pointer sprite is set up here
        for name in ('mouse_show', 'mouse_hide', 'mouse_show_unlocked', 'mouse_hide_unlocked', 'mouse_hide_in_area',
                     'mouse_hide_in_window', 'mouse_show_from_area', 'mouse_show_from_window', 'mouse_refresh',
                     'mouse_sprite_update'):
            if name in self.sides.functions and name in self.sides.public:
                add(name, lambda side, *a: 0, silent=True)
        # the host's own timer: the port reads of the retrace loop move it
        add('dos_timer_tick', lambda side: None, silent=True, host_only=True)
        return out


def worlds(sides, states=real.STATES[:3]):
    """The screen states with the script in the place of the machine."""
    base = real.worlds(sides, states, screen=True)
    files = sides.flow_files = real.Files()
    sides.restore(base[0])
    script = Script(sides)
    script.files = files
    for name in ('host_service', 'dos_timer_tick', 'dos_work_time', 'dos_pass_time'):
        sides.functions.setdefault(name, {'result': ['v'], 'arguments': [], 'file': 'services', 'line': 0})
    sides.add_region('arena', world.BYTE, ARENA_BYTES, ARENA)
    sides.left_out = sides.left_out_always = ('recording_ticks', 'arena')
    out = []
    stubs = script.stubs()
    sides.plant(stubs)
    script.watch_host()
    # the stubs' INT instructions are code, which each world restores
    code = [bytes(sides.m.uc.mem_read(a, n)) for a, n in sides.code_spans]
    for state in base:
        sides.restore((state[0], state[1], state[2], code))
        sides.add_region('arena', world.BYTE, ARENA_BYTES, ARENA)
        sides.set_int('clock_flags', 3)
        sides.set_int('mouse_disabled', 0)       # the widget scan looks at it
        for name in ('clock_ticks', 'clock_ui_ticks', 'clock_game_ticks', 'clock_countdown'):
            sides.set_int(name, 0, 4)
        sides.point('fame_channel', 'palette_active', 765)   # the byte that blinks
        out.append(sides.save())

    # A read ticks only when it is code of a translated function: the host
    # calls host_service() in front of those reads and of no others.
    report = json.loads((core.WORK / 'translation/tree/build/port/v100/report.json').read_text())
    translated = {n for item in report['files'] for n, f in (item.get('functions') or {}).items()
                  if f['status'] != 'omitted'}
    publics = sorted((at, name) for name, at in sides.public.items())
    addresses = [a for a, _ in publics]

    # A 32-bit variable is read as two words, and a comparison stops behind
    # the first when that decides it: a tick at the first word read, none at
    # the other word when it follows within a few instructions.
    last = [None, 0, 0]

    def read(uc, kind, address, size, value, data):
        at = sides.m.reg('cs') * 16 + sides.m.reg('ip')
        k = bisect.bisect_right(addresses, at) - 1
        if k < 0 or publics[k][1] not in translated:
            return
        word = address - data
        if size == 2 and last[0] == data and last[1] == word ^ 2 and 0 < at - last[2] <= 12:
            last[0] = None
            return
        last[:] = data, word, at
        script.step(0)

    from unicorn import UC_HOOK_MEM_READ
    for name in CLOCKS:
        at = sides.public[name]
        last_byte = at + (1 if name.startswith('mouse') else 3)
        sides.m.uc.hook_add(UC_HOOK_MEM_READ, read, at, begin=at, end=last_byte)
    # code that ran while the states were made was translated without the hooks
    sides.m.uc.ctl_flush_tb()
    sides.port_limit = 100000
    # their strings here have no conversions, so nothing more is read
    sides.fixed_only = ('window_print', 'dialog_show', 'text_format_draw')
    sides.script = script
    return out


TRIAL = diff.trial


def trial(sides, name, tokens, seed):
    """With ^window or ^closed the case starts from the window of a factory or
    a starport (function_diff_window.py). !N turns on change N of a library
    with planted changes, behind the making of the state."""
    if name in sides.stubs:
        raise ValueError('%s is a stub here: a row of it would compare the stub' % name)
    places, call = (), sides.call
    sides.left_out, sides._cache = sides.left_out_always, None
    if in_window((name, tokens)):
        sides.window_now, tokens = window.begin(sides, tokens, seed)
        places = sides.window_now.places

    def changed(*arguments, **options):
        results = call(*arguments, **options)
        if name == 'purchase_build':        # a number of widgets, in bytes
            results = tuple(fractions.Fraction(result, size) for result, size in zip(results, window.sizes(sides)))
        return results

    sides.script.begin(seed, places)
    sides.call = changed
    try:
        difference, outcome = TRIAL(sides, name, tokens, seed)
    finally:
        del sides.call
    if not difference and places and '^bare' not in tokens:
        opened = '^window' in tokens or name in ('purchase_setup', 'purchase_run')
        dos, host = window.capacity(sides) if opened else (0, 0)
        if dos != host:
            difference = {'arguments': '', 'differences': 'purchase_capacity without the widgets: %r' % [dos, host]}
    if not difference and sides.script.taken[0] != sides.script.taken[1]:
        difference = {'arguments': '', 'differences': 'events taken: %r' % sides.script.taken}
    if not difference and sides.script.written[0] != sides.script.written[1]:
        difference = {'arguments': '', 'differences': 'files written differ: %r' % sorted(sides.script.written[0])}
    return difference, outcome


def table(rows=None):
    return [(line.split()[0], line.split('#')[0].split()[1:])
            for line in (rows or tables.TABLE_FLOW).split('\n') if line.strip()]


def in_window(entry):
    return bool({'^window', '^closed'} & set(entry[1]))


def windows(sides, states, entries):
    """Makes the windows if a row asks for them."""
    if any(map(in_window, entries)):
        window.make(sides, states, diff.LIMIT)


def load(rebuild, shared=None):
    if rebuild or not (core.WORK / 'game.so').exists():
        core.build()
    shared = shared or core.WORK / 'game.so'
    sides = core.Sides(shared, json.loads((core.WORK / 'types.json').read_text()))
    sides.path = shared
    out = worlds(sides)
    diff.trial = trial
    diff.LIMIT = 100_000_000
    return sides, out


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('--build', action='store_true')
    parser.add_argument('-n', type=int, default=12, help='cases of each function')
    parser.add_argument('-j', type=int, default=4)
    parser.add_argument('--open', action='store_true', help='the rows that are not equal (TABLE_FLOW_OPEN)')
    parser.add_argument('names', nargs='*')
    options = parser.parse_args()
    rows = tables.TABLE_FLOW_OPEN if options.open else None
    entries = [e for e in table(rows) if not options.names or e[0] in options.names]
    sides, states = load(options.build)
    windows(sides, states, entries)
    diff.BUDGET, diff.ALARM = 120, 60
    records = diff.parallel(sides, states, entries, options.n, options.j)
    text = diff.report(sides, records)
    print('\n'.join(text))
    name = 'report-flow-open' if options.open else 'report-flow'
    (core.WORK / (name + '.txt')).write_text('\n'.join(text) + '\n')
    (core.WORK / (name + '.json')).write_text(json.dumps(records, indent=1))
    return 0


if __name__ == '__main__':
    sys.exit(main())
