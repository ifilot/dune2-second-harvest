#!/usr/bin/env python3
"""The cycles that the library of the port charges for its work
(src/native/dos/cost.h) against the original.

  python3 tests/native/dos/cost_check.py

Runs the cases of the other checks of these modules, a part of them, once
more: every call goes to the original under the emulator, where dos_cost.py
counts its instructions, and to the C, which adds to dos_cycles. For every
routine the sums over all its calls may differ by TOTAL, and a call by ONE of
its cycles or by FEW, whichever is more; a call that draws nothing is not
looked at. time_probe.py measured the same routines under DOSBox itself.
Rejection: the same C with one number changed fails."""
import ctypes as C
import random
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE), str(ROOT/'tools')]
import dos_cost

TOTAL, ONE, FEW = .05, .40, 150


class Watch:
    """Machine.call, with the cycles of each call of the original and of the
    call of the C before (first) or behind it."""

    def __init__(self, machine, lib, first=False):
        self.rows, self.first, self.name = {}, first, None
        self.cost = dos_cost.Cost(machine)
        self.original, self.cycles = machine.call, C.c_uint32.in_dll(lib, 'dos_cycles')
        self.before = self.cycles.value
        machine.call = self.call

    def call(self, target, *words, **options):
        self.finish()
        self.cost.start()
        result = self.original(target, *words, **options)
        self.name, self.want, self.words = target, self.cost.count, words
        if self.first:
            self.finish()
        self.before = self.cycles.value
        return result

    def finish(self):
        if self.name:
            got = (self.cycles.value-self.before) & 0xffffffff
            self.rows.setdefault(self.name, []).append((self.want, got, self.words))
        self.name = None


def graphics(number=0):
    import graphics_check as g
    pair, r = g.Pair('cost'), random.Random(1)
    w = Watch(pair.m, pair.lib)
    pair.arrange('game')
    pair.select(0)
    for _ in range(6):
        x, y, width, height = r.randrange(200), r.randrange(100), r.randrange(1, 120), r.randrange(1, 100)
        pair.call('rectangle_copy', x, y, 200-x, 100-y, width, height, 0, 2)
        pair.call('rectangle_copy_columns', x >> 3, y, 25-(x >> 3), 100-y, (width+15) >> 3, height, 2, 0)
        pair.call('rectangle_to_page', x >> 3, y, (width+15) >> 3, height, (g.CALLER, 1))
        pair.call('rectangle_from_page', x >> 3, y, (width+15) >> 3, height, (g.CALLER, 1))
        pair.call('rectangle_fill', x, y, x+width-1, y+height-1, 12)
        pair.call('rectangle_xor', x, y, x+width-1, y+height//4, 12)
        for x2, y2 in ((x, y), (x+width, y), (x, y+height), (x+width, y+height)):
            pair.call('line_draw', x, y, x2, y2, 5)
    pair.call('page_copy', 1, 2, (0, 0))
    pair.call('page_clear_selected')
    pair.write((g.CALLER, 0x1000), g.pak_member('DUNE.PAK', 'IBM.PAL'))
    pair.call('remap_generate', (g.CALLER, 0x1000), (g.CALLER, 0x2000), 12, 85)
    for name in 'NEW8P.FNT', 'NEW6P.FNT':
        pair.write((g.CALLER, 0x4000), g.pak_member('DUNE.PAK', name))
        pair.set_font((g.CALLER, 0x4000))
        pair.call('glyph_font_set')
        for k in range(40):
            pair.write((g.CALLER, 0xF000), bytes((k & 1 and 5, 9, 7, 0)))
            pair.call('glyph_colors_range_set', (g.CALLER, 0xF000), 0, 1)
            pair.call('glyph_draw', r.randrange(33, 122), r.randrange(280), r.randrange(180))
    pair.write((g.CALLER, 0x2000), bytes(r.randrange(1, 0xb0) for _ in range(0x1100)))
    pair.write((g.CALLER, 0x10), bytes(r.randrange(256) for _ in range(512)))
    pair.call('tile_source_set', 5, (g.CALLER, 0x2000), (g.CALLER, 0x10), 512)
    for size in 1, 2:
        pair.call('tile_size_set', size, size, 0)
        for _ in range(20):
            pair.call('tile_draw', r.randrange(400), r.randrange(38), r.randrange(180), r.randrange(6))
    w.finish()
    rows, names = {}, {struct.unpack('<HH', pair.m.read(pair.table[0], pair.table[1]+offset, 4))[::-1]: name
                       for name, (offset, _, _) in g.ENTRIES.items()}
    for target, found in w.rows.items():
        rows[names.get(target, target)] = found
    return {name: found for name, found in rows.items() if isinstance(name, str)}


def sprites(defines=()):
    import sprite_check as s
    side = s.Sprites(defines)
    w = Watch(side.m, side.lib)
    s.run_real(side, 400, 3)
    for name, frame, _, index in s.real_sprites()[::12]:
        side.b[s.DATA].load(side.m, frame, 0x10)
        side.one(0x10, 160, 100, 0, 0xc000, {})
    w.finish()
    return {'_raster_draw': w.rows['_raster_draw']}


def small():
    import pagechg_check
    import remap_check
    import stiprect_check
    rows = {}
    for side, run in ((remap_check.Remap(), lambda side: (side.colours(random.Random(1), 50), side.rect(random.Random(1), 60))),
                      (pagechg_check.Pages(), lambda side: side.run(random.Random(1), 40)),
                      (stiprect_check.Stipple(), lambda side: side.run(random.Random(1), 150))):
        w = Watch(side.m, side.lib)
        run(side)
        w.finish()
        rows.update(w.rows)
    # A width or height of 0 stands for 65536 there.
    rows['_page_rect_remap'] = [row for row in rows['_page_rect_remap'] if 0 not in row[2][2:4]]
    return rows


def streams():
    import decode_check as d
    import delta_check
    import textdraw_check
    import wsaframe_check
    rows = {}

    class Machine(d.Machine):
        """Each of these checks makes its own; the C is called first."""

        def __init__(self):
            super().__init__()
            watches.append(Watch(self, lib, True))
    watches = []
    for module, load, run in (
            (delta_check, lambda: delta_check.load('cost_delta'), lambda lib: delta_check.check(lib, True)),
            (textdraw_check, lambda: textdraw_check.load('cost_text'),
             lambda lib: textdraw_check.check(lib, [body for _, body in d.members('FNT')], True))):
        lib = load()
        module.Machine = Machine
        run(lib)
        rows.update(watches[-1].rows)
    lib = d.build('cost_decode', [d.NATIVE/'engine/files/decode.c', d.STUBS])
    d.Machine = Machine
    side = d.Decode(lib)
    for name, body in list(d.members('CPS'))[:12]:
        side.four(name, body[10+struct.unpack_from('<H', body, 8)[0]:], 64000, bytes(64000))
    rows.update(watches[-1].rows)
    lib = wsaframe_check.load('cost_frame')
    wsaframe_check.Machine = Machine
    wsaframe_check.check(lib, wsaframe_check.pictures(), True)
    # The last 13 are the defect with 65536 pixels or rows.
    rows['_wsa_frame_placement'] = watches[-1].rows['_wsa_frame_placement'][:-13]
    return rows


def judge(rows, show=True):
    good = True
    for name, calls in sorted(rows.items()):
        calls = [call for call in calls if call[1]]
        if not calls:
            continue
        want, got = (sum(call[k] for call in calls) for k in (0, 1))
        worst = max(calls, key=lambda c: abs(c[0]-c[1])-max(FEW, ONE*c[0]))
        ok = abs(want-got) <= TOTAL*want and abs(worst[0]-worst[1]) <= max(FEW, ONE*worst[0])
        good &= ok
        if show:
            print('%-28s %5d calls, %11d cycles, the port %+.2f %%; worst %d for %d%s' % (
                name.strip('_'), len(calls), want, 100*(got-want)/want, worst[1], worst[0], '' if ok else '  FAIL %r' % (worst[2],)))
    return good


def main():
    good = True
    for family in graphics, sprites, small, streams:
        good &= judge(family())
    if judge(sprites(['COST_OF_A_ROW=60']), False):
        print('REJECTION FAILED: a wrong number for the rows of a sprite passes')
        good = False
    else:
        print('rejection: a wrong number for the rows of a sprite is found')
    return 0 if good else 1


if __name__ == '__main__':
    raise SystemExit(main())
