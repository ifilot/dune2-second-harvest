#!/usr/bin/env python3
"""What a whole-function run of overlay code needs from hooks.

  python3 tests/native/dos/overlay_emu_survey.py [count]

For the first count functions of the overlays (default 60), two things:

run     the function is called once on the freshly loaded program, with zero
        arguments, every interrupt and port hooked and doing nothing. This
        shows only the path that zeroed globals give.
static  every INT, IN and OUT in the routines it can reach by direct far and
        near calls, and whether it can reach a call through a pointer. A
        routine is taken to run from its public to the next one. This is an
        upper bound: not all of these paths are taken."""
import bisect
import collections
import struct
import sys
from pathlib import Path

from capstone import CS_ARCH_X86, CS_MODE_16, Cs

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from dune2_port_emu_overlay import OverlayMachine  # noqa: E402

m = OverlayMachine()
stubs = {o.stub_seg: o for o in m.overlays.values()}

# Public code: linear address -> name.
code_end = m.load * 16 + min(start for name, (start, _) in m.segments.items() if name == '_FARDATA')
starts = {}
for name, (seg, off) in m.publics.items():
    s, o = m.symbol(name)
    linear = s * 16 + o
    if (linear < code_end or (m.load + seg) in stubs) and name not in ('__AHSHIFT', '__AHINCR'):
        starts.setdefault(linear, name)
order = sorted(starts)
limits = [code_end] + [o.code_seg * 16 + o.code_size for o in m.overlays.values()]
decoder = Cs(CS_ARCH_X86, CS_MODE_16)


def scan(linear):
    """(interrupts and ports, callees, has an indirect call) of one routine."""
    at = bisect.bisect_right(order, linear)
    end = min([e for e in limits if e > linear] + order[at:at + 1])
    needs, callees, pointer = set(), set(), False
    code = bytes(m.uc.mem_read(linear, end - linear))
    ah = None
    for ins in decoder.disasm(code, linear):
        op, args = ins.mnemonic, ins.op_str
        if op == 'mov' and args.startswith('ah, 0x') or op == 'mov' and args.startswith('ax, 0x'):
            ah = int(args.split(', ')[1], 16) >> (8 if args[1] == 'x' else 0)
        if op == 'int':
            number = int(args, 0)
            needs.add('INT %02Xh' % number + ('/%02X' % ah if number in (0x21, 0x10) and ah is not None else ''))
        elif op in ('in', 'out', 'insb', 'outsb'):
            needs.add('port I/O')
        elif op == 'lcall' and ins.bytes[0] == 0x9a:
            off, seg = struct.unpack_from('<HH', ins.bytes, 1)
            o = stubs.get(seg)
            if o:
                target = next(t for t, e in o.stubs.items() if e == off)
                callees.add(o.code_seg * 16 + target)
            else:
                callees.add(seg * 16 + off)
        elif op == 'call' and ins.bytes[0] == 0xe8:
            callees.add(int(args, 16))
        elif op in ('call', 'lcall'):
            pointer = True
    return needs, {c for c in callees if c in starts}, pointer


cache = {}


def reach(linear):
    seen, work, needs, pointer = set(), [linear], {}, False
    while work:
        at = work.pop()
        if at in seen:
            continue
        seen.add(at)
        if at not in cache:
            cache[at] = scan(at)
        own, callees, indirect = cache[at]
        pointer |= indirect
        for n in own:
            needs.setdefault(n, set()).add(starts[at])
        work.extend(callees)
    return needs, pointer


class Stop(Exception):
    pass


def run(name):
    mm = OverlayMachine()
    seen = []

    def handler(number):
        def on(machine):
            linear = machine.reg('cs') * 16 + machine.reg('ip')
            # int86() writes its INT instruction on the stack and calls it.
            at = ('the stack (int86)' if linear >= 0x80000 else
                  starts[order[bisect.bisect_right(order, linear) - 1]].lstrip('_'))
            seen.append('INT %02Xh/%02X in %s' % (number, machine.reg('ah'), at))
            if len(seen) > 40 or (number == 0x21 and machine.reg('ah') == 0x4c):
                raise Stop
        return on

    mm.on_int = {n: handler(n) for n in range(256)}
    mm.on_in = lambda port, size: (seen.append('IN %Xh' % port), 0)[1]
    try:
        mm.call(name, *[0] * 10, limit=300_000)
        outcome = 'returns'
    except Stop:
        outcome = 'stopped at exit or after 40 interrupts'
    except RuntimeError as error:
        text = str(error)
        outcome = ('no return in 300000 instructions' if text.startswith('no return') else
                   'fails: ' + text.split(' at ')[0]) + ' in ' + mm.where(mm.reg('cs'), mm.reg('ip'))
    if mm.ports_out:
        seen.extend('OUT %Xh' % p for p, _, _ in mm.ports_out[:20])
    return outcome, collections.Counter(seen)


def main():
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 60
    functions = []
    for name, (seg, off) in m.publics.items():
        o = stubs.get(m.load + seg)
        if o and off in o.stubs:
            functions.append((o.row, off, name))
    print('%d overlay functions; the first %d:' % (len(functions), min(count, len(functions))))
    for row, off, name in sorted(functions)[:count]:
        outcome, seen = run(name)
        needs, pointer = reach(m.overlays[row].code_seg * 16 + off)
        print('%d +%04X %s' % (row, off, name[1:]))
        print('    run: %s%s' % (outcome, ''.join('; %s x%d' % kv for kv in sorted(seen.items()))))
        print('    static: %s%s' % (', '.join(sorted(needs)) or 'nothing',
                                    '; calls through pointers' if pointer else ''))
    print('Routines that hold the interrupts and ports, over all %d functions:' % len(functions))
    total = collections.defaultdict(set)
    for row, off, _name in functions:
        for need, where in reach(m.overlays[row].code_seg * 16 + off)[0].items():
            total[need] |= where
    for need, where in sorted(total.items()):
        print('    %s: %s' % (need, ' '.join(sorted(w.lstrip('_') for w in where))))


if __name__ == '__main__':
    main()
