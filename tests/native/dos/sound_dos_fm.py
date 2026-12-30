"""The FM chip in a recording of sound_dos_record.py, against the driver of
the port (part of sound_dos_check.py).

The recording has the sequences that the original started, with the emulated
time at which the reader saw them, and every write of the chip. Driver makes
the same starts with alfxdrv.c of the port and compares: in each interrupt,
72 a second, the same registers have to get the same values in the same order.
Nothing else is fitted but the interrupt in front of which a start came, as the
reader sees a start some milliseconds late, more on a busy host; follow()
keeps the few best choices until one of them is alone in giving the writes."""
import cmath
import ctypes
import itertools
import json
import math
import subprocess
from pathlib import Path

from sound_reference import capture

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
PERIOD = 16572 * 1000 / 1193182         # of the timer interrupt, milliseconds
EARLY, LATE = 8, 9                      # interrupts between a start and its line
BEAM = 400
GAP = 30000                             # DOSBox ends a capture after this silence
WORST = 25                              # differing interrupts, then it gives up


def runs(folder):
    """The lines of events.jsonl for each run of the program."""
    result, before = [[]], 0
    for line in (Path(folder) / 'events.jsonl').read_text().splitlines():
        row = json.loads(line)
        if row['ticks'] < before - 5:
            result.append([])
        before = row['ticks']
        result[-1].append(row)
    return result


def starts(rows):
    """(kind, ms, bank, sequence, its first four bytes); in place of the bytes
    a list of the other starts seen in the same look when they are not known"""
    # audio_sequence_select sets the name first. When a bank is loaded, three
    # stops (sequence 0) follow with ten ticks between, and then the new file
    # is loaded; an empty name only releases the old one.
    result, put, loaded, waiting, stops, taken = [], 0, '', [], 0, -1
    for at, row in enumerate(rows):
        if 'bank' in row and at > taken:
            waiting.append(row['bank'].upper().split('.')[0])
        if 'starts' in row:
            ring, count = bytes.fromhex(row['starts']), (row['put'] - put) % 16
            for i in range(count):
                number = ring[(put + i) % 16]
                stops += number == 0
                while number and (stops >= 3 or not loaded):
                    if not waiting:
                        # The reader can see the start just before the name.
                        later = at + 1
                        while later < len(rows) and 'bank' not in rows[later] and 'starts' not in rows[later]:
                            later += 1
                        if later == len(rows) or not rows[later].get('bank') or rows[later]['ms'] > row['ms'] + 300:
                            break
                        waiting, taken = [rows[later]['bank'].upper().split('.')[0]], later
                    stops = stops - 3 if loaded else 0
                    loaded = waiting.pop(0)
                    if loaded:
                        result.append(('bank', row['ms'], loaded + '.ADL', None, None))
                if number:
                    stops = 0
                first = bytes.fromhex(row['first'])
                result.append(('start', row['ms'], loaded and loaded + '.ADL', number,
                               first if i == count - 1 else [(ring[(row['put'] - 1) % 16], first)]))
            put = row['put']
    return result


def note_on(register, value):
    return 0xb0 <= register <= 0xb8 and value & 32


def by_tick(writes):
    """{interrupt: [(register, value)]}; the first write is in number 0."""
    phase = cmath.phase(sum(cmath.exp(2j * math.pi * t / PERIOD) for t, _, _ in (writes[60:4000] or writes)))
    low = phase / (2 * math.pi) * PERIOD - 2.2      # they come up to 8 ms after the interrupt
    first, result = (writes[0][0] - low) // PERIOD, {}
    for time, register, value in writes:
        result.setdefault(int((time - low) // PERIOD - first), []).append((register, value))
    return result


class State:
    def __init__(self, other=None):
        self.data, self.bank, self.changed, self.bad, self.next = None, None, None, 0, 1
        self.registers, self.log, self.at = {}, None, {}
        if other:
            self.__dict__.update(other.__dict__)
            self.registers, self.at = dict(other.registers), dict(other.at)


class Driver:
    def __init__(self, files, build, include):
        library = build / 'libsound_dos_replay.so'
        subprocess.run(['gcc', '-shared', '-fPIC', '-O2', '-Isrc/native', '-Isrc/native/dos', '-Isrc/native/dos/sound',
                        '-I' + str(include), str(HERE / 'sound_dos_replay.c'), 'src/native/sound/alfx.c', '-o',
                        str(library)], cwd=ROOT, check=True)
        self.c, self.files = ctypes.CDLL(str(library)), files
        self.held = None                # the bank that the driver has now
        self.out = ctypes.create_string_buffer(32768)

    def written(self):
        count = self.c.replay_written(self.out)
        raw = self.out.raw[:2 * count]
        return list(zip(raw[::2], raw[1::2]))

    def command(self, number, ax=0, cx=0, dx=0):
        return self.c.callable_command(number, ax, cx, dx)

    def obey(self, state, event, first=None):
        kind, _, bank, number, known = event
        self.held = state.bank = None   # its bytes can change now
        if kind == 'end':               # driver_remove: the timer is gone first
            self.command(3)
            return
        if kind == 'bank':
            data = self.files[bank][120:]
            memory = ctypes.create_string_buffer(data, len(data))
            self.c.callable_bank(memory, len(data))
            self.c.callable_bank_forget(memory)
            return
        first = first or known
        # As driver_callable_play: the two bytes that carry the volume.
        if state.changed:
            sequence, priority, level = state.changed
            self.command(0x0a, sequence, priority, 1)
            self.command(0x0a, sequence, level, 3)
            state.changed = None
        if first and first[0] != 9:
            state.changed = number, self.command(9, number, 0, 1), self.command(9, number, 0, 3)
            self.command(0x0a, number, first[1], 1)
            self.command(0x0a, number, first[3], 3)
        self.command(6, number)

    def scaled(self, bank, number, volume):
        """The first bytes of a sequence as driver_callable_play leaves them."""
        data = self.files[bank]
        at = 120 + int.from_bytes(data[120 + 2 * number:122 + 2 * number], 'little')
        head = bytearray(data[at:at + 4])
        if head[0] != 9:
            head[1], head[3] = head[1] * volume >> 8, 0x3f - (((0x3f - head[3]) & 255) * volume >> 8)
        return bytes(head)

    def choices(self, event):
        """What the first bytes can have been: known, or by the volume of what
        was started in the same moment, or full volume, or the least, with
        which the driver can refuse it."""
        kind, _, bank, number, first = event
        if kind != 'start':
            return [None]
        if not isinstance(first, list):
            # The bytes of the file itself: the reader looked between the old
            # start giving them back and the next one setting its own.
            if first == self.scaled(bank, number, 256) != self.scaled(bank, number, 255):
                return [self.scaled(bank, number, 255), first]
            return [first]
        other, seen = first[0]
        like = {self.scaled(bank, number, v) for v in range(52, 256) if self.scaled(bank, other, v) == seen}
        return sorted(like | {self.scaled(bank, number, v) for v in (52, 255)})

    @staticmethod
    def new(registers, writes):
        """Those that change a register, as DOSBox writes them down."""
        result = []
        for register, value in writes:
            if registers.get(register, 0) != value:
                registers[register] = value
                result.append((register, value))
        return result

    def keep(self, state):
        data = ctypes.create_string_buffer(0x6bf)
        if state.bank is None:
            state.bank = self.held = ctypes.create_string_buffer(16384)
            self.c.replay_get(data, state.bank)
        else:
            self.c.replay_get(data, None)
        state.data = data.raw

    def take(self, state):
        self.c.replay_set(state.data, None if self.held is state.bank else state.bank)
        self.held = state.bank

    def follow(self, rows, captures, until=None, held=False, late=0):
        """Play the starts of one run; captures is a list of (registers,
        writes), used up from the front. Returns a dict: ticks and writes
        compared, wrong [(tick, ours, theirs)], at {number of the event:
        tick}, stream [(tick, register, value)] of the original, rest: what
        of the last capture belongs to the next run."""
        events = starts(rows)
        if late:                        # the first start was made that much earlier
            events[:2] = [(kind, ms - late, *rest) for kind, ms, *rest in events[:2]]
        image = self.files['ALFX.DRV']
        self.c.callable_load(image, len(image))
        self.command(2)
        state = State()
        events = [None] + events + [('end', None, None, None, None)]
        end = len(events) - 1
        writes, wrong, stream, compared, other = self.written(), [], [], 0, []
        tick, now, rest = 0, events[1][1], None

        def silent():
            """Go on without a capture until a note begins one."""
            nonlocal tick, now
            before = self.new(state.registers, writes)
            del writes[:]
            while state.next < end or now < events[end - 1][1] + 60000:
                while state.next < end and events[state.next][1] <= now:
                    self.obey(state, events[state.next], self.choices(events[state.next])[-1])
                    state.at[state.next] = tick
                    state.next += 1
                self.c.callable_service()
                made = self.written()
                for i, (register, value) in enumerate(made):
                    if note_on(register, value) and state.registers.get(register, 0) != value:
                        return made[i:]
                    state.registers[register] = value
                tick, now = tick + 1, now + PERIOD
            return None

        while True:
            begun = silent()
            if begun is None:
                break
            if not captures:
                state.bad += 1          # DOSBox would have begun a capture
                state.log = (state.log, (tick, begun, []))
                break
            registers, theirs = captures.pop(0)
            # What DOSBox wrote at the head of the capture: the registers.
            other += [(tick, r, v, registers[r]) for r, v in state.registers.items()
                      if not 0xb0 <= r <= 0xb8 and registers.get(r, v) != v]
            notes = {r: (registers if held else state.registers).get(r, 0) for r in range(0xb0, 0xb9)}
            held = False
            start_ms = now
            if until is not None:
                cut = next((i for i, w in enumerate(theirs) if start_ms + w[0] > until), None)
                if cut is not None:
                    left = dict(registers)
                    for _, r, v in theirs[:cut]:
                        left[r] = v
                    rest, theirs = (left, theirs[cut:]), theirs[:cut]
            table, base = by_tick(theirs), tick
            state.registers = {**registers, **notes}
            ours = self.new(state.registers, begun)
            state.bad += ours != table[0]
            if ours != table[0]:
                state.log = (state.log, (tick, ours, table[0]))
            self.keep(state)
            beam, last = [state], max(table)
            for number in range(1, last + 1):
                want, tried = table.get(number, []), []
                at_ms = start_ms + number * PERIOD
                for one in beam:
                    most = least = 0
                    while one.next + most < end:
                        seen = events[one.next + most][1]
                        if at_ms < seen - EARLY * PERIOD:
                            break
                        most += 1
                        if at_ms > seen + LATE * PERIOD:
                            least = most
                    for count in range(least, most + 1):
                        for firsts in itertools.product(*map(self.choices, events[one.next:one.next + count])):
                            tried.append(self.step(State(one), events, firsts, want, base + number, False))
                    if one.next == end and (0x52, 0x3f) in want:
                        tried.append(self.step(State(one), events, (None,), want, base + number, True))
                tried.sort(key=lambda one: one.bad)
                # One difference more than the best is kept while starts are near.
                near = tried[0].next < end and at_ms > events[tried[0].next][1] - (EARLY + 2) * PERIOD
                more = tried[0].bad + near
                beam, seen = [], set()
                for one in tried:
                    if one.bad > more:
                        break
                    key = one.data, one.next, one.changed
                    if key not in seen and len(beam) < BEAM:
                        seen.add(key)
                        beam.append(one)
                if beam[0].bad > WORST:
                    break
            state = beam[0]
            compared += sum(map(len, table.values()))
            stream += [(base + number, r, v) for number in sorted(table) for r, v in table[number]]
            tick, now = base + number + 1, start_ms + (number + 1) * PERIOD
            self.take(state)
            if state.bad > WORST or state.next > end or rest:
                break
            # Then nothing for half a minute, or to the end of the run.
            quiet = tick
            while (state.next < end or captures) and (tick - quiet) * PERIOD < GAP - 3 * PERIOD:
                while state.next < end and events[state.next][1] <= now:
                    self.obey(state, events[state.next], self.choices(events[state.next])[-1])
                    state.at[state.next] = tick
                    state.next += 1
                self.c.callable_service()
                ours = self.new(state.registers, self.written())
                if ours:
                    state.bad += 1
                    state.log = (state.log, (tick, ours, []))
                tick, now = tick + 1, now + PERIOD
        log = state.log
        while log:
            wrong.insert(0, log[1])
            log = log[0]
        return dict(ticks=tick, writes=compared, wrong=wrong, heads=other, stream=stream, rest=rest, ended=state.next > end,
                    starts=[(state.at.get(i), *events[i][2:]) for i in range(1, end) if events[i][0] == 'start'],
                    unused=end - state.next if state.next < end else 0)

    def step(self, state, events, firsts, want, tick, over):
        self.take(state)
        for number, first in enumerate(firsts, state.next):
            if events[number][0] == 'end':
                self.c.callable_service()
            self.obey(state, events[number], first)
            state.at[number] = tick
        state.next += len(firsts)
        if not over:
            self.c.callable_service()
        ours = self.new(state.registers, self.written())
        if ours != want:
            state.bad += 1
            state.log = (state.log, (tick, ours, want))
        self.keep(state)
        return state


def captures(folder):
    return [capture(path) for path in sorted(Path(folder).glob('*.dro'))]


def follow_all(driver, folder):
    """The result of follow for each run of a recording."""
    files, everything, results, held = captures(folder), runs(folder), [], False
    for number, rows in enumerate(everything):
        until = None
        if number + 1 < len(everything):
            first = everything[number + 1][0]
            until = first['ms'] - first['ticks'] * 1000 / 60 - 600
        # A reader that came after the first start does not know when it was.
        for late in range(0, 2000, 100) if 'starts' in rows[0] or any(
                'starts' in row and row['ms'] == rows[0]['ms'] and row['put'] for row in rows[:6]) else (0,):
            left = list(files)
            result = driver.follow(rows, left, until, held, late)
            if not result['wrong'] or result['wrong'][0][0] > 1000:
                break
        files = left
        held = False
        results.append(result)
        if result['rest']:
            registers, writes = result['rest']
            at = next((i for i, w in enumerate(writes) if note_on(*w[1:])), None)
            if at is not None:
                for _, r, v in writes[:at]:
                    registers[r] = v
                zero = writes[at][0]
                held = True
                files.insert(0, (registers, [(t - zero, r, v) for t, r, v in writes[at:]]))
    return results, sum(len(writes) for _, writes in files)
