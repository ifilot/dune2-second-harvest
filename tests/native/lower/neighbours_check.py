#!/usr/bin/env python3
"""The neighbours that adaptations stand for, in v1.0 and in v1.07.

An adaptation that guards a read behind an array writes down the value that
the DOS program finds there, and that value is the neighbour's. The proofs
(tests/native/dos/undefined_reads_check.py, map_area_check.py,
tests/native/lower/region_cycle_check.py) read v1.0. The table of v1.07 is
made from v1.0's by the text of the statement, and v1.07 links its data in
another order: the same statement can have another neighbour there. This
check reads both programs: the places by name from each link map
(build/original/{v100,v107}/DUNE2.MAP, written by
tools/dune2_port_asm.py --build), the values from each reference file, and
the replacement from each table of adaptations.

  python3 tests/native/lower/neighbours_check.py

For each version and adaptation: what the program has there, and whether
the replacement of that version's table says the same. Rejections: a copy of
v1.07's bytes with the word behind layout_neighbors changed must fail U11;
v1.07's program with v1.0's table (the table as it was carried over before
this check) must fail U8, U9, U10, U13 and V1.
"""
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
import dune2_version  # noqa: E402
from dune2_port_reach import Map  # noqa: E402

MAPS = {'v100': 'build/original/v100/DUNE2.MAP', 'v107': 'build/original/v107/DUNE2.MAP'}
TABLES = {'v100': 'src/native/dos/adaptations.json', 'v107': 'src/native/dos/adaptations-v107.json'}
COLOURS = b'\0\0\x0c' + bytes(9)


class Program:
    def __init__(self, key, data=None):
        self.key = key
        self.version = dune2_version.get(key)
        self.map = Map(ROOT / MAPS[key])
        self.data = data if data is not None else self.version.read()
        self.header = struct.unpack_from('<H', self.data, 8)[0] * 16

    def at(self, name):
        return self.map.publics['_' + name]

    def bytes(self, linear, count):
        return self.data[self.header + linear:self.header + linear + count]

    def word(self, linear):
        return struct.unpack('<H', self.bytes(linear, 2))[0]

    def signed(self, linear):
        return struct.unpack('<h', self.bytes(linear, 2))[0]

    def behind_colours(self):
        """The four bytes behind the colour string of credits.c, which is
        found by its bytes in that file's part of DGROUP."""
        found = []
        for first, length, module, _kind, group in self.map.parts:
            if module == 'credits.c' and group == 'DGROUP':
                part = self.bytes(first, length)
                found += [part[m.start() + 12:m.start() + 16] for m in re.finditer(re.escape(COLOURS), part)]
        return found[0].decode('latin-1') if len(found) == 1 else '%d places' % len(found)

    def text_name(self, number):
        """The name of a text number in the version's text.h."""
        text = self.version.source('include/text.h').read_text(errors='replace')
        names = re.findall(r'#define\s+(STR_\w+)\s+%d\b' % number, text)
        return names[0] if len(names) == 1 else '%d names for %d' % (len(names), number)


def items(p):
    """(adaptation, what the program has there, value, what the
    replacement of the table must contain: texts, or None where the same
    replacement holds for every value that the check accepts)."""
    sprites = 355 if p.key == 'v107' else 354   # the number of entries of the version's array
    yield 'S1', 'area_offsets behind unit_wobble_offsets, bytes', p.at('area_offsets') - p.at(
        'unit_wobble_offsets'), None
    yield 'D2', 'region_colors2 behind region_colors, bytes', p.at('region_colors2') - p.at('region_colors'), None
    yield 'U6', 'C0 sets vector 0 to CS:0174', bytes.fromhex('b800258cca8edaba7401cd21') in p.bytes(0, 0x300), None
    behind = p.behind_colours()
    yield 'U8', 'the four bytes behind the colour string', behind, [behind + '");']
    letter = p.word(p.at('house_info') - 2 * 30 + 0x10)
    yield 'U9', 'house_info[-2].voice_letter', letter, ['? %s' % p.text_name(letter)]
    rows = [p.signed(p.at('unit_types') + i * 90 + 0x2D) for i in range(27, 32)]
    yield 'U10', 'build_priority of unit_types rows 27..31', rows, (
        [': 0) >', ': 0))'] if rows == [0] * 5 else
        ['%s == 27 ? %d : %s == 28 ? %d : %s == 29 ? %d' % (n, rows[0], n, rows[1], n, rows[2]) for n in ('i', 'best')]
        + ['%s == 30 ? %d : %d)' % (n, rows[3], rows[4]) for n in ('i', 'best')])
    yield 'U11', 'layout_sizes behind layout_neighbors, bytes; its first word', (
        p.at('layout_sizes') - p.at('layout_neighbors'), p.word(p.at('layout_neighbors') + 7 * 32)), [': 1)']
    labels = [p.word(p.at('structure_types') + i * 0x60) for i in range(1, 19)]
    yield 'U12', 'label_text of the structure type rows 1..18 is above 10', min(labels) > 10, None
    yield 'U13', 'the doubleword behind sprites[%d]' % (sprites - 1), p.bytes(p.at('sprites') + sprites * 4, 4).hex(), [
        'number > %d' % (sprites - 1)]
    if p.key == 'v107':
        layout = p.word(p.at('structure_types') + 25 * 96 + 0x3A)
        edges = [p.word(p.at('layout_edges') + layout * 16 + 2 * d) for d in range(8)]
        yield 'V1', 'the layout DOS reads for a sandworm and that row of layout_edges', (layout, edges), [
            '{%s}' % ', '.join(map(str, edges))]


# What every adaptation was written for; the values that differ between
# the versions come from the program and are compared with the table.
SAME = {'S1': 32, 'D2': 12, 'U6': True, 'U11': (7 * 32, 1), 'U12': True, 'U13': '00000000'}
def failures_of(program, table, show=True):
    """The adaptations of the table that do not fit the program."""
    entries = {entry['id']: '\n'.join(entry['replacement']) for entry in
               json.loads((ROOT / TABLES[table]).read_text())['adaptations']}
    failed = []
    for name, what, value, texts in items(program):
        problem = None
        if name in SAME and value != SAME[name]:
            problem = 'the adaptation was written for %s' % (SAME[name],)
        elif name not in entries:
            problem = 'no such adaptation in the table'
        elif texts and not all(text in entries[name] for text in texts):
            problem = 'the replacement does not say so'
        if show:
            print('%s %-4s %s: %s%s' % (program.version.title, name, what, value,
                                        '  FAIL: ' + problem if problem else ''))
        if problem:
            failed.append(name)
    return failed


def main():
    for key, path in MAPS.items():
        if not (ROOT / path).is_file():
            print('no %s: run python3 tools/dune2_port_asm.py --build%s' % (path, ' --version v107' if key == 'v107'
                                                                         else ''))
            return 77
    v100, v107 = Program('v100'), Program('v107')
    failures = len(failures_of(v100, 'v100')) + len(failures_of(v107, 'v107'))
    # Rejections.
    data = bytearray(v107.data)
    data[v107.header + v107.at('layout_neighbors') + 7 * 32] ^= 2
    planted = failures_of(Program('v107', bytes(data)), 'v107', show=False)
    carried = failures_of(v107, 'v100', show=False)
    for what, found, wanted in (('a copy of v1.07 with the word behind layout_neighbors changed', planted, ['U11']),
                                ('v1.07 with the table of v1.0', carried, ['U8', 'U9', 'U10', 'U13', 'V1'])):
        ok = found == wanted
        print('%s: %s is refused for %s' % ('ok' if ok else 'FAIL', what, ', '.join(found) or 'nothing'))
        failures += not ok
    print('%d failures' % failures)
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
