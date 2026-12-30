#!/usr/bin/env python3
"""Make src/native/dos/adaptations-v107.json from adaptations.json.

  python3 tests/native/dos/adaptations_v107.py            write the file
  python3 tests/native/dos/adaptations_v107.py --check    exit 1 if it differs

The adaptations name lines of v1.0 and their SHA-256. In the source of v1.07
(src/dune2-v107 over src/dune2) each entry is one of:
  shared    the file is that of v1.0: the entry as it is
  moved     the same lines, found by aligning the two files (the new numbers
            and, for the same text, the same hash)
  by hand   BY_HAND below: the text changed, or the fault is gone
An entry that is none of these stops the script. NEW has the entries for code
that only v1.07 has. Run it again after adaptations.json or a source changed.
"""
import difflib
import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
V100 = ROOT / 'src/dune2'
V107 = ROOT / 'src/dune2-v107'
CONFIG = ROOT / 'src/native/dos/adaptations.json'
OUTPUT = ROOT / 'src/native/dos/adaptations-v107.json'

# id of adaptations.json: None and why the entry is not needed, or the lines of
# v1.07 (found by their text) with their replacement.
GONE = {
    'L1': 'text_trim of v1.07 tests the length before it looks at the last character',
    'U16': 'purchase_text of v1.07 tests the pointer first',
    'U19': 'fame_heading of v1.07 no longer reads through fame_channel before it is set',
}
BY_HAND = {
    'U13': dict(old=['    if (number > 355) return 0; /* v1.07: v1.0 has 354 */'],
                new=['    if (number > 354) return 0;'],
                reason='sprites[355] is past the array of 355'),
    'U11': dict(old=['        if (offset[i]) {', '            int terrain;', '',
                     '            tile = center + offset[i];'],
                new=['        if (i < 16 ? offset[i] : 1) {', '            int terrain;', '',
                     '            tile = center + (i < 16 ? offset[i] : 1);'],
                reason='offset[16] behind the table'),
    # The same statements as in v1.0, behind other neighbours: v1.07 links
    # its data in another order (tests/native/lower/neighbours_check.py
    # reads both programs).
    'D3': dict(old=['    if (house_pool[index].flags & HOUSE_FLAG_USED) return &house_pool[index];',
                    '    return 0;'],
               new=['    if (house_pool[index].flags & HOUSE_FLAG_USED) return &house_pool[index];',
                    '    {',
                    '        /* The interrupt vectors at 0000:0000, as DOSBox sets them. */',
                    '        static House absent = {0x0174, 0x01A2, 0x0008, 0x0070, 0x0008,',
                    '                               0x0070, 0x0008, 0x00080070UL, 0x0070,',
                    '                               0x1060, -0x1000, 0x1060, -0x1000, 0x1060,',
                    '                               0x0511F000UL};',
                    '',
                    '        absent.unit_maximum = 0x0008;',
                    '        return &absent;',
                    '    }'],
               reason='as v1.0; the high word of location is the offset of the handler of INT 8, '
                      '0511h in v1.07, 0519h in v1.0',
               proof='tests/native/dos/v107_reads_check.py'),
    'U8': dict(old=['    glyph_colors_set((Bytes) "\\0\\0\\14\\0\\0\\0\\0\\0\\0\\0\\0");'],
               new=['    glyph_colors_set((Bytes) "\\0\\0\\14\\0\\0\\0\\0\\0\\0\\0\\0\\0CRED");'],
               reason='16 bytes read of a shorter literal; "CREDITS" follows it in v1.07, "IBM.PAL" in v1.0',
               proof='tests/native/dos/v107_reads_check.py, tests/native/lower/neighbours_check.py'),
    'U9': dict(old=['                            house_info[owner].voice_letter);'],
               new=['                            owner == VOICE_SET_FINALE',
                    '                                ? STR_SAND_WARRIOR',
                    '                                : house_info[owner].voice_letter);'],
               reason='house_info[-2]; that word is fame_ranks[3].text in v1.07, fame_ranks[1].text in v1.0',
               proof='tests/native/dos/v107_reads_check.py, tests/native/lower/neighbours_check.py'),
    'U10': dict(old=['                if (best == -1 || unit_types[i].build_priority >',
                     '                                      unit_types[best].build_priority)'],
                new=['                if (best == -1 ||',
                     '                    (i < 27 ? unit_types[i].build_priority',
                     '                     : i == 27 ? 3856 : i == 28 ? 128 : i == 29 ? 784',
                     '                     : i == 30 ? -26592 : -10720) >',
                     '                        (best < 27 ? unit_types[best].build_priority',
                     '                         : best == 27 ? 3856 : best == 28 ? 128 : best == 29 ? 784',
                     '                         : best == 30 ? -26592 : -10720))'],
                reason='unit_types rows 27..31 lie behind the array; in v1.07 on the explosion tables, '
                       'in v1.0 on words that are 0',
                proof='tests/native/dos/v107_reads_check.py, tests/native/lower/neighbours_check.py'),
}
NEW = [
    dict(id='V1', file='game/refer.c',
         old=['        tile += layout_edges',
              '            [structure_types[object->type].layout]',
              '            [(Facing_To_8(position_heading(object->position, position)) + 4) &',
              '             7];'],
         new=['        {',
              '            /* layout_edges[58], which DOS reads for a sandworm: words of',
              '             * string literals of unitdata.c */',
              '            static const unsigned sandworm_edges[8] =',
              '                {29295, 29284, 24948, 27502, 30510, 24947, 21504, 28257};',
              '',
              '            tile += (object->type < STRUCTURE_TYPES',
              '                         ? layout_edges[structure_types[object->type].layout]',
              '                         : sandworm_edges)',
              '                [(Facing_To_8(position_heading(object->position, position)) + 4) &',
              '                 7];',
              '        }'],
         reason='the type of a unit indexes structure_types, of 19 entries; for the sandworm (25), '
                'the only unit from 19 on whose script calls the routine, DOS reads layout 58 and then '
                'behind layout_edges, of 7 rows. No play gives a sandworm a structure as its target',
         proof='tests/native/dos/v107_reads_check.py'),
    dict(id='H2', file='game/scenload.c',
         old=['        SCEN.reinforcements[i].left = atoi(NEXT()) * 6 + 1;', "        /* DEFECT: a '+' after the time should set repeat, but strtok has", '         * cut value at its first comma, so this tests the first letter of', '         * the house name and repeat is 0. */', '        if (*strtok(value, ",") == \'+\')', '            tile = 1;', '        else', '            tile = 0;'],
         new=['        {', '            Text when = NEXT();', '            SCEN.reinforcements[i].left = atoi(when) * 6 + 1;', '            if (dos_repeating_reinforcements()', "                    ? when && strchr(when, '+')", '                    : *strtok(value, ",") == \'+\')', '                tile = 1;', '            else', '                tile = 0;', '        }'],
         reason='NOT a correction of DOS but a choice of the player (1.0.7+), in v1.07 only: with '
                '--repeating-reinforcements a \'+\' behind the time of a reinforcement line sets repeat, as '
                'the files write it; the original tests the first letter of the house, so repeat is never set. '
                'Without that option dos_repeating_reinforcements gives 0 and the test is the original\'s',
         proof='tests/native/dos/classic107plus_check.py'),
    dict(id='H3', file='game/structur.c',
         old=['    building->flags |= STRUCTURE_FLAG_DECAYS;', '    building->hitpoints_max = info->hitpoints;'],
         new=['    if (!dos_slabs_stop_decay() || !site)',
              '        building->flags |= STRUCTURE_FLAG_DECAYS;',
              '    building->hitpoints_max = info->hitpoints;'],
         reason='NOT a correction of DOS but a choice of the player (1.0.7+), in v1.07 only: with '
                '--slabs-stop-decay a building placed wholly on slabs (site above 0) does not get the flag '
                'that lets it decay, which the original sets on every building. One with a tile without a slab '
                'has it from the branch above; one without a site (a computer house) gets it as before',
         proof='tests/native/dos/classic107plus_check.py'),
    dict(id='V2', file='game/gameloop.c',
         old=['        if (!stricmp(argv[1], "GER")) {'],
         new=['        if (argv[1] && !stricmp(argv[1], "GER")) {'],
         reason='with FRE as the only word argv[1] is a null pointer',
         proof='none: DOS compares the bytes at 0:0, which are not "GER"'),
]


def lines_of(path):
    return path.read_bytes().decode('latin-1').replace('\r\n', '\n').split('\n')


def digest(lines):
    return hashlib.sha256(''.join(line + '\n' for line in lines).encode('latin-1')).hexdigest()


def path_of(name):
    return V107 / name if (V107 / name).is_file() else V100 / name


def places(lines, block):
    return [i + 1 for i in range(len(lines) - len(block) + 1) if lines[i:i + len(block)] == block]


def only_place(name, block, what):
    found = places(lines_of(path_of(name)), block)
    if len(found) != 1:
        raise SystemExit('%s: %s: %d places in the v1.07 file' % (what, name, len(found)))
    return found[0]


def moved(entry, old, new):
    """The first line in new of the entry's lines, which are unchanged there,
    or None."""
    first, last = entry['first_line'] - 1, entry['last_line']
    for tag, i1, i2, j1, _j2 in difflib.SequenceMatcher(None, old, new, autojunk=False).get_opcodes():
        if tag == 'equal' and i1 <= first and last <= i2:
            return j1 + first - i1 + 1
    found = places(new, old[first:last])
    return found[0] if len(found) == 1 else None


# Files of src/dune2 that v1.07 has no code of: the translator, which reads
# src/dune2 behind src/dune2-v107, must pass over them.
NO_CODE = {'game/scensave.c': 'v1.07 has no code of it'}


def statement(lines, line):
    """The lines of the statement that begins at a line, as the translator
    takes them for the hash of an entry of order_sites
    (tools/dune2_port_lower.py, statement_lines)."""
    last = line
    while last < len(lines) and not any(mark in lines[last - 1] for mark in ';{'):
        last += 1
    return lines[line - 1:last]


def order_sites(table):
    """The table of the orders of evaluation (docs/classic.md,
    The translator) for v1.07. An entry names a
    statement by its first line and the hash of its lines: it is shared
    (the file is that of v1.0) or moved (v1.07's file has the statement as
    often as v1.0's; the same one in order). A statement that v1.07 has not
    gets no entry. That v1.07's code evaluates a moved statement as v1.0's
    does is not shown here: tests/native/lower/order_check.py compares the
    instructions of the two listings."""
    result = []
    for entry in table:
        name = entry['file']
        if not (V107 / name).is_file():
            result.append(entry)
            continue
        old, new = lines_of(V100 / name), lines_of(V107 / name)
        block = statement(old, entry['line'])
        before, after = places(old, block), places(new, block)
        if before and len(before) == len(after):
            result.append(dict(entry, line=after[before.index(entry['line'])]))
    return result


def generate():
    config = json.loads(CONFIG.read_text())
    entries, counts, hand = [], dict.fromkeys(('shared', 'moved', 'by hand', 'gone', 'new'), 0), set()
    for entry in config['adaptations']:
        name, ident = entry['file'], entry['id']
        if not (V107 / name).is_file():
            counts['shared'] += 1
            entries.append(entry)
            continue
        old, new = lines_of(V100 / name), lines_of(V107 / name)
        block = old[entry['first_line'] - 1:entry['last_line']]
        if digest(block) != entry['sha256']:
            raise SystemExit('%s: adaptations.json does not fit src/dune2' % ident)
        if ident in GONE:
            hand.add(ident)
            counts['gone'] += 1
            continue
        if ident in BY_HAND:
            hand.add(ident)
            change = BY_HAND[ident]
            first = only_place(name, change['old'], ident)
            entries.append(dict(entry, first_line=first, last_line=first + len(change['old']) - 1,
                                sha256=digest(change['old']), replacement=change['new'],
                                reason=change['reason'], proof=change.get('proof', entry['proof'])))
            counts['by hand'] += 1
            continue
        first = moved(entry, old, new)
        if first is None:
            raise SystemExit('%s: %s %d..%d: not in the v1.07 file; say what to do in BY_HAND or GONE'
                             % (ident, name, entry['first_line'], entry['last_line']))
        entries.append(dict(entry, first_line=first, last_line=first + len(block) - 1))
        counts['moved'] += 1
    unused = (set(GONE) | set(BY_HAND)) - hand
    if unused:
        raise SystemExit('no entry of adaptations.json: %s' % ' '.join(sorted(unused)))
    for change in NEW:
        first = only_place(change['file'], change['old'], change['id'])
        entries.append(dict(id=change['id'], file=change['file'], first_line=first,
                            last_line=first + len(change['old']) - 1, sha256=digest(change['old']),
                            replacement=change['new'], reason=change['reason'], proof=change['proof']))
        counts['new'] += 1
    config = dict(config, adaptations=entries)
    if config.get('order_sites'):
        config['order_sites'] = order_sites(config['order_sites'])
    config['skip_files'] = dict(config.get('skip_files') or {}, **NO_CODE)
    return config, counts


def text_of(config):
    return json.dumps(config, indent=1) + '\n'


def main():
    config, counts = generate()
    print('adaptations of v1.07: %d entries: %s; %d of v1.0 not needed' % (
        len(config['adaptations']), ', '.join('%d %s' % (n, k) for k, n in counts.items() if k != 'gone'),
        counts['gone']))
    if '--check' in sys.argv:
        if not OUTPUT.is_file() or OUTPUT.read_text() != text_of(config):
            print('FAIL: %s is not what this script makes' % OUTPUT.name)
            return 1
        return 0
    OUTPUT.write_text(text_of(config))
    return 0


if __name__ == '__main__':
    sys.exit(main())
