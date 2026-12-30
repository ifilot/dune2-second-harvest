#!/usr/bin/env python3
"""Record a session from the original program and look into its memory.

  dos_probe.py --session FILE --out-dir DIR [--every MS] [--log]

This is tools/dune2_play_session.py --record with an observer that only
reads. The emulator is a child of this process, so /proc/PID/mem can be read;
nothing is written and no breakpoint is set. Beside the recording it leaves
in DIR/reference:

  memory/NAME.bin   the first megabyte of the machine at the moment of the
                    frame of checkpoint NAME, with the name of the load
                    segment in memory/load.txt
  observed.json     for each checkpoint where the pointer was then (DS:6770,
                    6772) and the count of clock_ticks (DS:6DB8);
                    host_session.py --exact keeps to both
  samples.txt       one line for each change of the clocks, as often as one
                    look every MS milliseconds of the host sees them:
                    emulated ms, DS:6DB8, 6DBC, 6DC0 (raw, interface and game
                    ticks), DS:70F4 (the generator of rand), DS:6DB2 (the 24
                    bits of random_next), DS:3594 (view_origin),
                    DS:3190 and 319C (units and structures on the map)

--log puts pin_log.asm into free memory of the machine (upper memory,
D100:0000, which nothing else uses) and leads the timer interrupt, the
keyboard interrupt and mouse_callback through it. In the copy of DUNE2.EXE
that is played, the first three bytes of the functions that traps() chooses
(PUSH BP, MOV BP,SP) become an INT that does the same and counts the call.
Nothing else is changed and the routines of the game still do all the work; a
record costs about a thousandth of a tick, the counting about a hundredth.
With it there is no samples.txt but

  log.bin           the records, 280 bytes each (the layout is in pin_log.asm),
                    in the order in which the machine took the interrupts
  log.json          for each start of the program the number of its first
                    record; the load segment; and the segments at which the
                    overlays lay, with the record from which on they did;
                    the functions that were counted; and the variables of
                    the game that are in each record
  calls.bin         the counted calls in their order, a word for each: the
                    number of the function in that list; 3FFh at each start;
                    8000h more while a sample plays

A pinned run of the port (pin_replay.py) follows this log.

The addresses come from the map of the link (make original), that of v1.07
with --version v107. Without --log they are those of v1.0,
and the program is found as tests/native/guard_reference.py does it.
"""
import json
import os
import re
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT/'tools'), str(ROOT/'tests/native')]
import guard_reference
import dune2_play_session as play

DGROUP = 0x332f     # image segment of the data
FIELDS = [(0x6db8, 'I'), (0x6dbc, 'I'), (0x6dc0, 'I'), (0x70f4, 'I'), (0x6db2, 'I'), (0x3594, 'H'), (0x3190, 'H'), (0x319c, 'H')]
EVERY = 1.0
LOG = False

# The log: where it lies, and what pin_log.asm needs to know of the program.
LOG_SEGMENT, RING, RECORD, RECORDS = 0xd100, 0x480, 280, 210
CALLS_SEGMENT, CALLS, MARK = 0xc900, 16384, 0x3ff
MOUSE_CALLBACK = bytes.fromhex('558bec83ec04')      # its first instructions
PROGRAM = None      # with --log: pin_replay.Program


# Called too often to be counted (more than twice in a pass of the main loop,
# as the profile of the port says), or looked for in memory by locate().
SKIP = set("""rand dos_rand random_next random_range position_tile position_x position_y unit_next unit_get
house_get Cell_Object pixel page_select remap_square put up low house_next unit_first window_select structure_next
driver_sample_active driver_sequence_active_b ui_list_dispatch mouse_in_rect menu_inside menu_index
queue_holds tile_x tile_y Cell_Building tile_pack stricmp toupper same_name skip Terrain_Type mouse_callback""".split())

# The memory pools, for which the port has code of its own.
OTHER = ('xmspool.c', 'memory.c', 'farptr.asm', 'memxfer.asm', 'swap.asm', 'xms.asm', 'ovrint.c', 'memfail.c')


def sample_driver(game):
    """A piece of SBDIG.ADV in SOUND.PAK that finds it in memory, its offset
    there, and the offset of the word with the state."""
    data = (game/'SOUND.PAK').read_bytes()
    at, entries = 0, []
    while True:
        offset = struct.unpack_from('<I', data, at)[0]
        if not offset:
            break
        end = data.index(b'\0', at+4)
        entries.append((offset, data[at+4:end].decode('ascii')))
        at = end+1
    offset = dict((name, offset) for offset, name in entries)['SBDIG.ADV']
    return data[offset+0x58f:offset+0x5cf], 0x58f, 0x14c


def traps(program):
    """[segment, offset, name, place in the file] of the functions to count:
    those that the port has (names), that begin with PUSH BP, MOV BP,SP."""
    import dune2_structure
    import pin_replay
    data, header, names = program.exe, program.header, pin_replay.addresses(program.port)
    bodies = {}
    for row in dune2_structure.parse(data, None)['fbov']['directory_entries']:
        if row['kind'] == 'overlay_segment_header':
            meta = row['overlay_metadata']
            bodies[meta['segment_paragraph']] = meta['code_file_range'][0]
    found = []
    for (segment, offset), (file, name) in sorted(pin_replay.functions(program).items()):
        at = bodies[segment]+offset if segment in bodies else header+16*segment+offset
        if file and file not in OTHER and name in names and name not in SKIP and data[at:at+3] == b'\x55\x8b\xec':
            found.append([segment, offset, name, at])
    return found


def locate(pid, mem):
    """Where the first byte of the machine lies in the emulator, and the load
    segment: found by the code of random_next and rand (as guard_reference.py
    does it for v1.0 only)."""
    code, second = PROGRAM.code('_random_next', 0x27), PROGRAM.code('_rand', 0x20)
    segment, offset = PROGRAM.public['_random_next']
    for line in Path('/proc/%d/maps' % pid).read_text().splitlines():
        fields = line.split()
        low, high = (int(v, 16) for v in fields[0].split('-'))
        if not fields[1].startswith('rw') or len(fields) > 5 or high-low < 16 << 20:
            continue
        data = os.pread(mem, high-low, low)
        at = data.find(code[5:])
        while at >= 0:
            image = at-5-16*segment-offset
            load = struct.unpack_from('<H', data, at-2)[0]-PROGRAM.dgroup
            rand = image+16*PROGRAM.public['_rand'][0]+PROGRAM.public['_rand'][1]
            if 0 < load < 0x7000 and data[rand:rand+3] == second[:3]:
                return low+image-16*load, load
            at = data.find(code[5:], at+1)
    raise ValueError('the program is not in memory')


class Probe(play.Session):
    place = None
    memory_now = None
    torn = False

    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        if not LOG:
            return
        exe = self.game/'DUNE2.EXE'
        data = bytearray(exe.read_bytes())
        if data != PROGRAM.exe:
            raise RuntimeError('not the program of the map')
        self.traps = traps(PROGRAM)
        if len(self.traps) > MARK:
            raise RuntimeError('too many functions to count')
        for number, (*_, at) in enumerate(self.traps):
            data[at:at+3] = bytes((0xcd, 0x60+(number >> 8), number & 255))
        exe.write_bytes(data)
        work = self.out/'pinlog'
        work.mkdir()
        for source, out in (('pin_log', 'pin_log.bin'), ('pin_start', 'pinlog.com')):
            subprocess.run(['nasm', '-f', 'bin', '-o', out, str(ROOT/('tests/native/dos/%s.asm' % source))],
                           check=True, cwd=work)
        (self.game/'PINLOG.COM').write_bytes((work/'pinlog.com').read_bytes())
        batch = (self.game/'PLAY.BAT').read_text(newline='')
        (self.game/'PLAY.BAT').write_text(re.sub('(?m)^@?DUNE2', lambda m: '@PINLOG.COM\r\n'+m.group(), batch), newline='')
        self.before = self.hashes()

    def start(self):
        super().start()
        (self.out/'memory').mkdir(exist_ok=True)
        self.observed = {}
        self.over_ = False
        self.watcher = threading.Thread(target=self.log_ if LOG else self.watch_, daemon=True)
        self.watcher.start()

    def stop(self):
        self.over_ = True
        if LOG and hasattr(self, 'watcher'):
            self.watcher.join(10)
        super().stop()

    def log_(self):
        """The watcher with --log: put the log in, and empty it."""
        mem = os.open('/proc/%d/mem' % self.emulator.pid, os.O_RDWR)
        starts, overlays, taken, last = [], [], 0, {}
        piece, place, state = sample_driver(self.game)
        callback, timer = PROGRAM.public['_mouse_callback'], PROGRAM.public['_timer_irq']
        stub, stubs_end = PROGRAM.stubs
        watched = PROGRAM.watched()
        fields = [PROGRAM.data('_clock_ticks'), PROGRAM.rand_state] + [PROGRAM.data(name) for name in (
            '_random_generator_state', '_mouse_x', '_mouse_lock', '_clock_flags')]
        driver = None
        log = (self.out/'log.bin').open('wb')
        calls, called = (self.out/'calls.bin').open('wb'), 0

        def write(at, data):
            os.pwrite(mem, data, self.place[0]+at)

        def read(at, size):
            return os.pread(mem, size, self.place[0]+at)
        home = 16*LOG_SEGMENT
        while not self.over_:
            if not self.place:
                self.find(mem)
                if self.place:
                    load = self.place[1]
                    write(home+4, struct.pack('<H', load+PROGRAM.dgroup))
                    write(home+0x14, struct.pack('<6H', *fields))
                    write(home+0x42, struct.pack('<%dH' % len(watched), *(at for _, at, _ in watched)))
                    entries = struct.unpack('<3H', read(home+0x24, 6))
                    write(home+0x0e, struct.pack('<HH', callback[1]+6, load+callback[0]))
                else:
                    time.sleep(.002)
                    continue
            for number, entry, at in ((8, entries[0], 6), (9, entries[1], 0xa)):
                vector = read(4*number, 4)
                offset, segment = struct.unpack('<HH', vector)
                # The handler of the game: timer_irq, or that of the keyboard.
                if (segment-load, offset) == timer if number == 8 else load <= segment < load+PROGRAM.dgroup:
                    write(home+at, vector)
                    write(4*number, struct.pack('<HH', entry, LOG_SEGMENT))
                    if number == 8:
                        starts.append(struct.unpack('<I', read(home, 4))[0])
            at = 16*(load+callback[0])+callback[1]
            if read(at, 6) == MOUSE_CALLBACK:
                write(at, struct.pack('<BHH', 0xea, entries[2], LOG_SEGMENT))
            if starts and (not driver or read(driver+place, len(piece)) != piece):
                found = read(0, 0xa0000).find(piece)
                driver = found-place if found >= 0 else None
                at = driver+state if driver else 0
                write(home+0x36, struct.pack('<HH', at & 15, at >> 4))
            count = struct.unpack('<I', read(home, 4))[0]
            while taken < count:
                first = taken % RECORDS
                n = min(count-taken, RECORDS-first)
                records = read(home+RING+first*RECORD, n*RECORD)
                if any(struct.unpack_from('<H', records, k*RECORD)[0] != taken+k & 0xffff for k in range(n)):
                    self.torn = True        # the log is no good: see below
                log.write(records)
                taken += n
            write(home+0x40, struct.pack('<H', taken & 0xffff))
            count_of_calls = struct.unpack('<I', read(home+0x32, 4))[0]
            while called < count_of_calls:
                first = called % CALLS
                n = min(count_of_calls-called, CALLS-first)
                calls.write(read(16*CALLS_SEGMENT+2*first, 2*n))
                called += n
            write(home+0x3a, struct.pack('<H', called & 0xffff))
            stubs = read(16*(load+stub), 16*(stubs_end-stub))
            for k in range(0, len(stubs), 16):
                if stubs[k:k+2] == b'\xcd\x3f' and k+0x12 <= len(stubs):
                    now = struct.unpack_from('<H', stubs, k+0x10)[0]
                    if now != last.get(k, 0):
                        last[k] = now
                        overlays.append([count, stub+k//16, now])
            time.sleep(EVERY/1000)
        log.close()
        calls.close()
        os.close(mem)
        if self.torn:
            print('dos_probe: a record of the log is not the one of its number', file=sys.stderr)
            return
        (self.out/'log.json').write_text(json.dumps(dict(starts=starts, load=load, overlays=overlays, traps=self.traps, watched=watched))+'\n')

    def find(self, mem):
        try:
            self.place = locate(self.emulator.pid, mem) if LOG else guard_reference.locate(self.emulator.pid, mem)
            (self.out/'memory/load.txt').write_text('%04x\n' % self.place[1])
        except (ValueError, OSError):
            self.place = None

    def watch_(self):
        mem = os.open('/proc/%d/mem' % self.emulator.pid, os.O_RDONLY)
        last = None
        low = min(a for a, _ in FIELDS)
        high = max(a for a, _ in FIELDS)+4
        with (self.out/'samples.txt').open('w') as log:
            while not self.over_:
                if not self.place:
                    self.find(mem)
                    if not self.place:
                        time.sleep(.3)
                    continue
                try:
                    data = os.pread(mem, high-low, self.place[0]+16*(self.place[1]+DGROUP)+low)
                except OSError:
                    break
                row = [struct.unpack_from('<'+kind, data, at-low)[0] for at, kind in FIELDS]
                if row != last:
                    ticks = self.clock.read(self.clock.address) if self.clock.memory else 0
                    log.write(' '.join(map(str, [ticks, *row]))+'\n')
                    last = row
                time.sleep(EVERY/1000)
        os.close(mem)

    def grab(self):
        frame = super().grab()
        if self.place:
            try:
                with open('/proc/%d/mem' % self.emulator.pid, 'rb', buffering=0) as mem:
                    self.memory_now = os.pread(mem.fileno(), 0x110000, self.place[0])
            except OSError:
                pass
        return frame


def note(session, args, name, entered, original=play.note_marks):
    if session.memory_now:
        (session.out/'memory'/(name+'.bin')).write_bytes(session.memory_now)
        data = 16*(session.place[1]+(PROGRAM.dgroup if LOG else DGROUP))
        pointer, ticks = (PROGRAM.data('_mouse_x'), PROGRAM.data('_clock_ticks')) if LOG else (0x6770, 0x6db8)
        session.observed[name] = dict(pointer=struct.unpack_from('<hh', session.memory_now, data+pointer),
                                      ticks=struct.unpack_from('<I', session.memory_now, data+ticks)[0])
        if LOG:
            session.observed[name]['record'] = struct.unpack_from('<I', session.memory_now, 16*LOG_SEGMENT)[0]
        (session.out/'observed.json').write_text(json.dumps(session.observed, indent=1)+'\n')
    return original(session, args, name, entered)


def main():
    global EVERY, LOG, PROGRAM
    args = sys.argv[1:]
    if '--log' in args:
        args.remove('--log')
        LOG = True
        import pin_replay
        PROGRAM = pin_replay.Program(args[args.index('--version')+1] if '--version' in args else 'v100')
    if '--every' in args:
        at = args.index('--every')
        EVERY = float(args[at+1])
        del args[at:at+2]
    play.Session, play.note_marks = Probe, note
    sys.argv[1:] = ['--record', *args]
    return play.main()


if __name__ == '__main__':
    raise SystemExit(main())
