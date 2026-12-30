#!/usr/bin/env python3
"""How many cycles functions of the original take, in a session under DOSBox.

  time_probe.py --functions NAME,NAME --session FILE --out-dir DIR

dos_probe.py with a stop watch (time_log.asm): the functions NAMEd, far ones
of the map that begin with PUSH BP, MOV BP,SP, are timed whenever they are
called. DOSBox runs as always, but as a Pentium, whose time stamp counter
gives its cycles; the game does not look for one. DIR/reference then has, beside
what dos_probe.py writes,

  times.txt    a line for each call: name, depth (how many functions that are
               timed were at work around it), begin, cycles, and the first
               twelve words of its arguments

A call includes the interrupts that came while it was at work, and about 90
cycles for each timed function that it called."""
import json
import os
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import dos_probe
import pin_replay
play = dos_probe.play

SEGMENT, RING, RECORD, RECORDS = 0xd100, 0x200+64*40, 36, 1500
NAMES, PROGRAM = [], None
# The routines of graphics.asm (the numbers are in its comments), which the map does not have.
GRAPHICS = {name: (0x200a, offset) for name, offset in dict(
    rectangle_copy=0x359, page_copy=0x4af, rectangle_to_page=0x502, remap_generate=0x5a1, rectangle_copy_columns=0x6e1,
    page_clear_selected=0x7a0, glyph_draw=0x7bd, glyph_font_set=0x90c, line_draw=0x957, tile_draw=0xb6a,
    rectangle_xor=0xc73, rectangle_fill=0xd3b, pixel_read=0xe3e, pixel_write=0xf80, rectangle_from_page=0x1026).items()}


class Timer(dos_probe.Probe):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        import dune2_structure
        exe = self.game/'DUNE2.EXE'
        data, bodies = bytearray(exe.read_bytes()), {}
        for row in dune2_structure.parse(PROGRAM.exe, None)['fbov']['directory_entries']:
            if row['kind'] == 'overlay_segment_header':
                meta = row['overlay_metadata']
                bodies[meta['segment_paragraph']] = meta['code_file_range'][0]
        for number, name in enumerate(NAMES):
            segment, offset = GRAPHICS[name] if name in GRAPHICS else PROGRAM.public['_'+name]
            at = bodies[segment]+offset if segment in bodies else PROGRAM.header+16*segment+offset
            if data[at:at+3] != b'\x55\x8b\xec':
                raise RuntimeError('%s begins with %s' % (name, data[at:at+3].hex()))
            data[at:at+3] = bytes((0xcd, 0x60, number))
        exe.write_bytes(data)
        subprocess.run(['nasm', '-f', 'bin', '-o', 'time_log.bin', str(HERE/'time_log.asm')], check=True, cwd=self.out)
        code = (self.out/'time_log.bin').read_bytes()
        entry = struct.unpack_from('<H', code, 8)[0]
        # MOV AX,D100h; MOV ES,AX; MOV SI,code; XOR DI,DI; MOV CX,length; REP MOVSB; the vector
        head = bytes.fromhex('b800d18ec0be%s31ffb9%sfcf3a431c08ec0' % (
            struct.pack('<H', 0x100+36).hex(), struct.pack('<H', len(code)).hex()))
        head += bytes.fromhex('26c7068001%s26c706820100d1cd20' % struct.pack('<H', entry).hex())
        (self.game/'TIMELOG.COM').write_bytes(head.ljust(36, b'\x90')+code)
        batch = (self.game/'PLAY.BAT').read_text(newline='')
        (self.game/'PLAY.BAT').write_text(dos_probe.re.sub('(?m)^@?DUNE2', lambda m: '@TIMELOG.COM\r\n'+m.group(), batch),
                                          newline='')
        self.before = self.hashes()

    def start(self):
        super().start()
        self.reader = threading.Thread(target=self.read_, daemon=True)
        self.reader.start()

    def stop(self):
        self.over_ = True
        if hasattr(self, 'reader'):
            self.reader.join(10)
        super().stop()

    def read_(self):
        while not self.place:
            if self.over_:
                return
            time.sleep(.01)
        mem, home, taken = os.open('/proc/%d/mem' % self.emulator.pid, os.O_RDWR), self.place[0]+16*SEGMENT, 0
        with (self.out/'times.txt').open('w') as log:
            while not self.over_:
                count = struct.unpack('<I', os.pread(mem, 4, home))[0]
                while taken < count:
                    first = taken % RECORDS
                    n = min(count-taken, RECORDS-first)
                    data = os.pread(mem, n*RECORD, home+RING+first*RECORD)
                    for at in range(0, len(data), RECORD):
                        number, depth, begin, end, *stack = struct.unpack_from('<HHII12h', data, at)
                        log.write('%s %d %d %d %s\n' % (NAMES[number], depth, begin, (end-begin) & 0xffffffff,
                                                       ' '.join(map(str, stack))))
                    taken += n
                os.pwrite(mem, struct.pack('<H', taken & 0xffff), home+4)
                time.sleep(.0005)
            log.write('# lost %d\n' % struct.unpack('<H', os.pread(mem, 2, home+6))[0])
        os.close(mem)


def main():
    global PROGRAM
    args = sys.argv[1:]
    at = args.index('--functions')
    NAMES[:] = args[at+1].split(',')
    del args[at:at+2]
    PROGRAM = pin_replay.Program('v100')
    play.CONF = play.CONF.replace('cputype=auto', 'cputype=pentium_slow')
    play.Session, play.note_marks = Timer, dos_probe.note
    sys.argv[1:] = ['--record', *args]
    return play.main()


if __name__ == '__main__':
    raise SystemExit(main())
