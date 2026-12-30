"""Observe the v1.0 Guard scripts in our own DOSBox play-session process.

Linux only. Use with --record and tests/dune2/play_session/native_factory.json.
The ordinary play-session runner still owns the copied inputs and framebuffer.
"""
from pathlib import Path
import json
import os
import struct
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import dune2_play_session as play


def word(data, at):
    return struct.unpack_from('<H', data, at)[0]


def linear(data, at):
    return word(data, at) + 16 * word(data, at + 2)


def longword(data, at):
    return struct.unpack_from('<I', data, at)[0]


def locate(pid, memory):
    # 29E0:0006 random_next has exactly one relocated immediate (DGROUP).
    # Verify the separate resident rand function against the same load bias.
    exe = (ROOT / 'build/dune2/reference/DUNE2.EXE').read_bytes()
    if play.sha(exe) != '1719d55103a6171626b58fa6c7d10cf821bdcf714e04ad9ae628bc8d8167ef38':
        raise ValueError('unexpected v1.0 reference')
    rng = exe[0x2ea06:0x2ea2d]
    for line in Path(f'/proc/{pid}/maps').read_text().splitlines():
        fields = line.split()
        lo, hi = (int(v, 16) for v in fields[0].split('-'))
        if not fields[1].startswith('rw') or len(fields) > 5 or hi-lo < 16 << 20:
            continue
        data = os.pread(memory, hi-lo, lo)
        pos = data.find(rng[5:])
        while pos >= 0:
            start = pos - 5
            base = start - 0x29e06
            load = word(data, start+3) - word(rng, 3)
            if (data[start:start+3] == rng[:3] and 0 < load < 0x7000 and
                    data[base+0x7d4:base+0x80b] == exe[0x53d4:0x540b]):
                return lo+base-load*16, load
            pos = data.find(rng[5:], pos+1)
    raise ValueError('v1.0 resident image not found')


class ObservedSession(play.Session):
    mapping = None
    last_tick = None

    def sample_round(self):
        # Record the random inputs immediately around the second script
        # round. Poll the owned guest only, with no writes or breakpoints.
        base, load = self.mapping
        ds = base + (load + 0x332f)*16
        end = time.monotonic() + 10
        with open(f'/proc/{self.emulator.pid}/mem', 'rb', buffering=0) as mem, \
                (self.out/'round.jsonl').open('w') as log, \
                (self.out/'stock.jsonl').open('w') as stock:
            previous = None
            while time.monotonic() < end:
                # DS:5788 deadline, DS:70F4 Borland state, DS:8EC1 stock.
                # One read reduces skew, though it can still catch a pass
                # between the rand call and the store.
                block = os.pread(mem.fileno(), 0x3800, ds + 0x5700)
                data = block[0x200:]
                tick = longword(data, 0x14c0)
                if tick >= 60:
                    break
                values = (tick, longword(data, 0x6a), linear(data, 0x52),
                          longword(data, 0x17f4), data[0x14b2:0x14b5].hex())
                if values != previous:
                    print(json.dumps(values), file=log)
                    print(json.dumps([tick, longword(block, 0x88), values[3],
                                      *struct.unpack_from('<27h', block, 0x37c1)]), file=stock)
                previous = values
                time.sleep(.0002 if tick >= 28 else .002)

    def grab(self):
        frame = super().grab()
        if self.clock.value < 48 or self.clock.value > 100:
            return frame
        pid = self.emulator.pid
        with open(f'/proc/{pid}/mem', 'rb', buffering=0) as mem:
            if self.mapping is None:
                self.mapping = locate(pid, mem.fileno())
            base, load = self.mapping
            ds = load + 0x332f
            data = os.pread(mem.fileno(), 0x8000, base + 16*ds)
            tick = longword(data, 0x6dc0)
            if tick == self.last_tick or not 17 <= word(data, 0x3190) <= 102:
                return frame
            pool = linear(data, 0x318c)
            program = linear(data, 0x349a + 4)
            if not (0 < pool < 0xa0000-102*128 and 0 < program < 0xa0000-5080):
                raise ValueError('invalid program or unit pool')
            if self.last_tick is None:
                threading.Thread(target=self.sample_round, daemon=True).start()
            units = os.pread(mem.fileno(), 102*128, base+pool)
            guards = []
            for i in range(word(data, 0x3190)):
                n = linear(data, 0x7b18+4*i) - pool
                if n % 128 or not 0 <= n < len(units):
                    raise ValueError('invalid unit reference')
                u = units[n:n+128]
                if u[0x4f] == 3:
                    guards.append(dict(index=word(u, 0), kind=u[2], tile=u[11]+64*u[13],
                                       pc=(linear(u, 18)-program)//2, delay=word(u, 16),
                                       facing=list(u[98:104]), frame=u[109], vm=u[26:71].hex()))
            # In this campaign slot 30 is the trike at 1824.
            u = units[30*128:31*128]
            row = dict(trike=u.hex(), program=program, move=longword(data, 0x595a),
                       load=load, ds=ds, pool=pool, tick=tick, turn=longword(data, 0x595e),
                       script=longword(data, 0x596a), rand=longword(data, 0x70f4),
                       rng=data[0x6db2:0x6db5].hex(), guards=guards)
            with (self.out/'guard.jsonl').open('a') as log:
                print(json.dumps(row), file=log)
            self.last_tick = tick
        return frame


if __name__ == '__main__':
    play.Session = ObservedSession
    raise SystemExit(play.main())
