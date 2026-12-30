#!/usr/bin/env python3
"""The values of adaptations-v107.json that stand for something the DOS
program finds in memory, checked on DUNE2.EXE v1.07.

  python3 tests/native/dos/v107_reads_check.py

adaptations-v107.json is made from v1.0's table, and the proofs of v1.0 read
v1.0. v1.07 links its data in another order and has other code around the
same statements. Here each value is read or measured on v1.07: routines of
the original under the 8086 emulator (dune2_port_emu_v107.py), for the
interrupt vectors the program in DOSBox, and compared with the text of the
table. Each comparison has a rejection: the value of v1.0's table, another
input or a changed copy of the memory must not pass.

Needs make original (status 77 without), DOSBox
for the vectors (NOT RUN for that part without it) and gcc.
"""
import ctypes
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import dune2_asset_export as assets  # noqa: E402
import dune2_port_emu_v107 as v107  # noqa: E402
import v107_tree  # noqa: E402

GAMES = {'v100': ROOT / 'binaries/game-v1.0', 'v107': ROOT / 'build/dune2/v107-files/game'}
TABLES = {key: {e['id']: e for e in json.loads((ROOT / 'src/native/dos' / name).read_text())['adaptations']}
          for key, name in (('v100', 'adaptations.json'), ('v107', 'adaptations-v107.json'))}
TABLE, OLD = TABLES['v107'], TABLES['v100']
DOSBOX = os.environ.get('DOSBOX', '/usr/bin/dosbox')
failures, not_run = [], []


def check(what, ok):
    print('%s %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        failures.append(what)


def text(entry):
    return '\n'.join(entry['replacement'])


def machine():
    """v1.07 with its overlays, and the table of facing that gameinit.c
    fills at run time (initialize_facing_table)."""
    m = v107.overlay_machine()
    table = m.alloc(16)
    m.write(table, 0, bytes(((((i + 8) & 0xf0) >> 4) << 4) | (((i + 16) & 0xe0) >> 5) for i in range(256)))
    m.write(*m.symbol('_facing_table'), struct.pack('<HH', 0, table))
    return m


def far(m, name, segment, offset=0):
    m.write(*m.symbol(name), struct.pack('<HH', offset, segment))


# ---------------------------------------------------------------- V1

def script_calls():
    """For each unit type of UNIT.EMC: the callbacks its script can reach."""
    program = None
    for pak in sorted(GAMES['v107'].glob('*.PAK')):
        for name, _offset, data in assets.parse_pak(pak.read_bytes()):
            if name == 'UNIT.EMC':
                program = data
    chunks, at = {}, 12
    while at < len(program):
        size = struct.unpack_from('>I', program, at + 4)[0]
        chunks[program[at:at + 4]] = program[at + 8:at + 8 + size]
        at += 8 + size + (size & 1)
    order, code = [struct.unpack('>%dH' % (len(chunks[t]) // 2), chunks[t]) for t in (b'ORDR', b'DATA')]
    result = []
    for start in order:
        seen, todo, calls = set(), [start], set()
        while todo:
            at = todo.pop()
            if at in seen or at >= len(code):
                continue
            seen.add(at)
            word, following = code[at], at + 1
            if word & 0x8000:                       # a jump
                todo.append(word & 0x7fff)
                continue
            operation, argument = (word >> 8) & 0x1f, 0
            if word & 0x4000:
                argument = word & 0xff
            elif word & 0x2000:
                argument, following = code[following], following + 1
            if operation == 0:                      # OP_JUMP
                todo.append(argument & 0x7fff)
                continue
            if operation == 14:                     # OP_CALLBACK
                calls.add(argument)
            if operation == 15:                     # OP_JUMP_UNLESS
                todo.append(argument & 0x7fff)
            if operation == 2 and argument == 1:    # a subroutine: the jump follows, then the return
                todo.append(following + 1)
            if operation == 8 and argument == 1:    # return
                continue
            todo.append(following)
        result.append(calls)
    return result


def team_kinds():
    kinds = set()
    for pak in GAMES['v107'].glob('*.PAK'):
        for name, _offset, data in assets.parse_pak(pak.read_bytes()):
            if name.startswith('SCEN') and name.endswith('.INI'):
                section = ''
                for line in data.decode('latin-1').splitlines():
                    line = line.strip()
                    if line.startswith('['):
                        section = line
                    elif section == '[TEAMS]' and '=' in line:
                        kinds.add(line.split('=')[1].split(',')[2])
    return kinds


def edge_run(m, unit_type, directions=8):
    """reference_edge_distance for a unit of the type and a structure: for
    each direction the layout word, the index into layout_edges (from its
    start, in bytes), the word read there and the result."""
    structure_types, edges = m.symbol('_structure_types'), m.symbol('_layout_edges')
    pool, unit = m.alloc(82 * 88 // 16 + 2), m.alloc(8)
    far(m, '_structure_pool', pool)
    far(m, '_script_object', unit)
    target = m.call('_reference_make', 5, 3)[0]     # structure 5
    segment, offset = m.symbol('_reference_edge_distance')
    code = m.read(segment, offset, 0x100)
    at_type = code.index(bytes.fromhex('268b9f'))           # mov bx, es:[bx+disp]
    at_edge = code.index(bytes.fromhex('03b7'), at_type)    # add si, [bx+disp]
    seen = []

    def hook(_uc, _address, _size, kind):
        register, displacement, table = (('es', at_type + 3, structure_types) if kind == 'type'
                                         else ('ds', at_edge + 2, edges))
        where = (m.reg('bx') + struct.unpack_from('<H', code, displacement)[0]) & 0xffff
        base = m.reg(register)
        relative = base * 16 + where - (table[0] * 16 + table[1])
        seen.append((relative, m.word(base, where)))

    hooks = [m.uc.hook_add(2 ** 2, hook, kind, segment * 16 + offset + at, segment * 16 + offset + at)
             for kind, at in (('type', at_type), ('edge', at_edge))]      # UC_HOOK_CODE
    here = (20 * 256 + 128,) * 2
    results = []
    for dx, dy in [(0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1)][:directions]:
        m.write(unit, 0, bytes(0x80))
        m.write(unit, 2, bytes([unit_type]))
        m.write(unit, 0x0a, struct.pack('<HH', *here))
        there = (20 + dx * 10, 20 + dy * 10)
        m.write(pool, 5 * 88 + 0x0a, struct.pack('<HH', there[0] * 256 + 128, there[1] * 256 + 128))
        seen.clear()
        distance = m.call('_reference_edge_distance', 0, unit, target)[0]
        results.append(dict(layout=seen[0][1], index=seen[1][0], word=seen[1][1], distance=distance,
                            there=there))
    for h in hooks:
        m.uc.hook_del(h)
    return results


def host_edges(entry, layouts, structure_layouts):
    """The replacement of V1, compiled for the host: the tile it adds for
    each unit type and direction."""
    program = '''#include <stdint.h>
#define STRUCTURE_TYPES 19
typedef struct { char type; long position; } Object;
static unsigned layout_edges[%d][8] = %s;
static struct { int layout; } structure_types[STRUCTURE_TYPES] = %s;
static int direction;
static int position_heading(long a, long b) { (void)a; (void)b; return 0; }
static int Facing_To_8(int facing) { (void)facing; return direction - 4; }
unsigned added(int type, int d)
{
    Object thing = { (char)type, 0 }, *object = &thing;
    long position = 0;
    unsigned tile = 0;
    direction = d;
%s
    return tile;
}
''' % (len(layouts), '{%s}' % ','.join('{%s}' % ','.join(map(str, row)) for row in layouts),
       '{%s}' % ','.join('{%d}' % v for v in structure_layouts), text(entry))
    with tempfile.TemporaryDirectory() as folder:
        (Path(folder) / 'v1.c').write_text(program)
        subprocess.run(['gcc', '-shared', '-fPIC', '-fsigned-char', str(Path(folder) / 'v1.c'),
                        '-o', str(Path(folder) / 'v1.so')], check=True)
        library = ctypes.CDLL(str(Path(folder) / 'v1.so'))
        library.added.restype = ctypes.c_uint
        return lambda kind, d: library.added(kind, d) & 0xffff


def v1():
    m = machine()
    edges, types = m.symbol('_layout_edges'), m.symbol('_structure_types')
    layouts = [[m.word(edges[0], edges[1] + 16 * row + 2 * d) for d in range(8)] for row in range(7)]
    of_types = [m.word(types[0], types[1] + 96 * t + 0x3a) for t in range(19)]
    worm = edge_run(m, 25)
    print('     sandworm: layout word %d, layout_edges index %d..%d bytes (7 rows: 112), words %s' % (
        worm[0]['layout'], min(r['index'] for r in worm), max(r['index'] for r in worm),
        [r['word'] for r in worm]))
    print('     distances %s; as an int, the largest is %d' % (
        [r['distance'] for r in worm], struct.unpack('<h', struct.pack('<H', max(r['distance'] for r in worm)))[0]))
    check('V1: a sandworm reads layout 58 and layout_edges[58]',
          all(r['layout'] == 58 and 58 * 16 <= r['index'] < 59 * 16 for r in worm))
    # The routine adds the word to the tile of the building, and measures to the tile's centre.
    def expected(run):
        tile = (run['there'][1] * 64 + run['there'][0] + run['word']) & 0xffff
        center = m.call('_tile_center', tile)
        return m.call('_position_distance', 20 * 256 + 128, 20 * 256 + 128, *center)[0]
    check('V1: the result is the distance to the centre of the tile of the building plus that word',
          all(expected(r) == r['distance'] for r in worm))
    by_index = {(r['index'] - 58 * 16) // 2: r['word'] for r in worm}
    dos = [by_index.get(d) for d in range(8)]
    for kind in (9, 2):
        run = edge_run(m, kind)
        check('V1: type %d reads its own layout row, inside layout_edges' % kind,
              all(r['layout'] == of_types[kind] and 0 <= r['index'] < 112 for r in run))
    host = host_edges(TABLE['V1'], layouts, of_types)
    check('V1: the table adds for a sandworm what DOS adds, 8 directions',
          [host(25, d) for d in range(8)] == dos)
    check('V1: the table adds for the types 0..18 what the source adds',
          all(host(t, d) == layouts[of_types[t]][d] for t in range(19) for d in range(8)))
    zero = dict(TABLE['V1'], replacement=['    tile += layout_edges[object->type < STRUCTURE_TYPES',
                                          '        ? structure_types[object->type].layout : 0][(Facing_To_8(0) + 4) & 7];'])
    check('V1 rejection: the earlier entry (layout 0 from type 19 on) differs for a sandworm',
          [host_edges(zero, layouts, of_types)(25, d) for d in range(8)] != dos)
    # Which unit types can call the routine: vm_fire is callback 8, vm_edge_distance 62.
    calls = script_calls()
    fire = [t for t in range(len(calls)) if 8 in calls[t]]
    edge = [t for t in range(len(calls)) if 62 in calls[t]]
    print('     UNIT.EMC: vm_fire in types %s; vm_edge_distance in %s' % (fire, edge))
    check('V1: of the types from 19 on only the sandworm (25) calls either',
          [t for t in fire + edge if t >= 19] == [25])
    check('V1: the projectiles (18..24) call only retire and delay',
          all(calls[t] == {15, 16} for t in range(18, 25)))
    check('V1: the sandworm does not call vm_edge_distance', 62 not in calls[25])
    check('V1 rejection: the walk finds vm_edge_distance for a tank', 62 in calls[9])
    kinds = team_kinds()
    check('V1: no scenario has a team that a sandworm could join (kinds %s)' % ', '.join(sorted(kinds)),
          bool(kinds) and 'Slither' not in kinds)


# ---------------------------------------------------------------- U and D

def u6():
    def preload(byte, longer=0):
        m = v107.Machine()
        m.set_word(segment, offset + 4, m.word(segment, offset + 4) + longer)     # the first row
        m.write(0, 0, bytes([byte, 0x01, 0x00, 0x10]))
        ax, dx = m.call('_file_preload_size', 0xffff, 0xffff, limit=30_000_000)
        return dx << 16 | ax
    m = v107.Machine()
    segment, offset = m.symbol('_file_catalogue')
    rows, total = 0, 0
    while m.word(segment, offset + rows * 19) or m.word(segment, offset + rows * 19 + 2):
        row = offset + rows * 19
        size = m.word(segment, row + 4) | m.word(segment, row + 6) << 16
        if m.read(segment, row + 18, 1)[0] & 6 and size:
            total += size + 16
        rows += 1
    got = preload(0x74), preload(0)
    check('U6: file_preload_size is %d with byte 74h at 0:0, %d with 0, sum of %d rows %d (load segment 1000h)'
          % (got + (rows, total)), got[0] == got[1] == total)
    other = preload(0x74, longer=1)
    check('U6 rejection: with the first row one byte longer the size is another', other != total)


def u7():
    """The byte lines[-1].end is the high byte of the DI that credits_scroll
    pushes: its caller's, and in v1.07 nobody between main and it uses DI.
    So it is the DI with which C0 calls main."""
    m = v107.Machine()
    data = v107.VERSION.read()
    header = struct.unpack_from('<H', data, 8)[0] * 16
    stack, sp = struct.unpack_from('<HH', data, 14)
    ip, cs = struct.unpack_from('<HH', data, 20)
    psp = m.load - 0x10
    m.write(psp, 0, bytes(256))
    m.set_word(psp, 2, 0x9000)
    m.set_word(psp, 0x2c, 0x0800)
    m.write(psp, 0x80, b'\0\r')
    m.write(0x0800, 0, b'A=B\0\0\x01\0C:\\DUNE2.EXE\0')
    # The start-up routines (#pragma startup) are not run: each call in the
    # loop of C0 becomes NOPs. They are C and library functions, which keep DI.
    start = data[header:header + 0x300]
    for call in (bytes.fromhex('26ff5f02'), bytes.fromhex('26ff5702')):     # far and near es:[bx+2]
        at = start.index(call)
        m.write(m.load, at, b'\x90' * len(call))

    def dos(m):
        service = m.reg('ax') >> 8
        if service == 0x30:
            m.set_reg('ax', 5)
            m.set_reg('bx', 0)
        elif service == 0x35:
            m.set_reg('es', 0)
            m.set_reg('bx', 0)
        elif service not in (0x25, 0x4a):
            raise RuntimeError('INT 21h service %02Xh' % service)
        m.set_reg('eflags', m.reg('eflags') & ~1)

    m.on_int[0x21] = dos
    m.on_int[0x1a] = lambda m: [m.set_reg(r, 0) for r in ('ax', 'cx', 'dx')]
    for name, value in (('cs', m.load + cs), ('ss', m.load + stack), ('sp', sp), ('ds', psp), ('es', psp),
                        ('eflags', 0x202), ('di', 0x0500), ('si', 0)):
        m.set_reg(name, value)
    main = v107.overlay_machine().stub_address('_main')      # main lies in an overlay
    m.uc.emu_start((m.load + cs) * 16 + ip, main[0] * 16 + main[1], count=3_000_000)
    reached = (m.reg('cs'), m.reg('ip')) == main
    di = m.reg('di')
    # credits_scroll: push si, push di behind sub sp,19Ch; the byte compared is at bp-19Fh.
    overlaid = v107.overlay_machine()
    segment, play = overlaid.symbol('_credits_play')
    module = overlaid.read(segment, 0, play + 0x200)
    prologue = bytes.fromhex('558bec81ec9c015657')      # credits_scroll
    between = bytes.fromhex('558bec83ec0a56')           # credits_play: push si only
    check('U7: C0 reaches main with DI %04X; credits_play pushes no DI; credits_scroll pushes it under its locals' % di,
          reached and prologue in module and module[play:][:len(between)] == between)
    check('U7: the byte is %02Xh, not CREDITS_SAME_ROW (5): as the table has it, the test is false' % (di >> 8),
          di >> 8 != 5 and 'count && ' in text(TABLE['U7']))
    check('U7 rejection: DI entered C0 as 0500h and did not stay', di != 0x0500)


def u8():
    def colours(source):
        m = v107.overlay_machine()
        where = m.alloc(2)
        literal = m.read(m.dgroup, offset, 16) if source is None else source
        m.write(where, 0, literal)
        m.call('_glyph_colors_set', 0, where)
        return bytes(m.uc.mem_read(0, where * 16)) + bytes(m.uc.mem_read((where + 2) * 16, 0xa0000 - (where + 2) * 16))

    m = v107.overlay_machine()
    # credits_play: push ds; mov ax, offset; push ax; call glyph_colors_set
    segment, play = m.symbol('_credits_play')
    code = m.read(segment, play, 0x400)
    target = m.symbol('_glyph_colors_set')
    offset = None
    for at in range(len(code) - 10):
        if code[at] == 0x1e and code[at + 1] == 0xb8 and code[at + 4] == 0x50 and code[at + 5] == 0x9a \
                and struct.unpack_from('<HH', code, at + 6) == (target[1], target[0]):
            offset = struct.unpack_from('<H', code, at + 2)[0]
    check('U8: credits_play gives glyph_colors_set the string at DS:%04X' % (offset or 0), offset is not None)
    literal = lambda entry: (re.search(r'"(.*)"', text(entry)).group(1).encode().decode('unicode_escape')
                             .encode('latin-1') + b'\0')[:16]
    original = colours(None)
    check('U8: glyph_colors_set leaves the same memory with the string of the table', colours(literal(TABLE['U8'])) == original)
    check('U8 rejection: with the string of v1.0 (%r) it does not' % literal(OLD['U8'])[12:], colours(literal(OLD['U8'])) != original)


def u9():
    m = machine()
    names = []
    load = m.symbol('_audio_effect_load')
    release = m.symbol('_driver_release')
    for where in (load, release):
        m.write(*where, bytes.fromhex('31c031d2cb'))        # xor ax,ax; xor dx,dx; retf

    def loaded(_uc, _address, _size, _user):
        top = m.reg('sp')
        offset, segment = m.word(m.reg('ss'), top + 4), m.word(m.reg('ss'), top + 6)
        names.append(m.read(segment, offset, 16).split(b'\0')[0])

    m.uc.hook_add(2 ** 2, loaded, None, load[0] * 16 + load[1], load[0] * 16 + load[1])
    segment, offset = m.symbol('_audio_voice_files')
    formats = [m.read(*reversed_pointer, 16).split(b'\0')[0] for reversed_pointer in
               ((m.word(segment, offset + 6 * i + 2), m.word(segment, offset + 6 * i)) for i in range(132))]
    formats = [f for f in formats if f.startswith(b'%')]
    m.set_word(*m.symbol('_driver_selected_sample'), 1)
    m.set_word(*m.symbol('_audio_effect_owner'), 0)
    m.call('_audio_effect_control', 0xfffe)                 # VOICE_SET_FINALE
    # The '%c' names: the letter is the low byte of the word the table names.
    header = (ROOT / 'src/dune2-v107/include/text.h')
    header = header if header.is_file() else ROOT / 'src/dune2/include/text.h'

    def letter(entry):
        name = re.search(r'\? (STR_\w+)', text(entry)).group(1)
        return int(re.search(r'#define\s+%s\s+(\d+)\b' % name, header.read_text(errors='replace')).group(1)) & 0xff

    def wanted(entry):
        return [f.replace(b'%c', bytes([letter(entry)])) for f in formats]

    got = [n for n in names if n in wanted(TABLE['U9']) or n in wanted(OLD['U9'])]
    check('U9: audio_effect_control(-2) asks for %d files with the letter %02Xh: %r' % (
        len(formats), letter(TABLE['U9']), got[:1]), len(formats) > 0 and got == wanted(TABLE['U9']))
    check('U9 rejection: the letter of v1.0\'s table (%02Xh) gives other names' % letter(OLD['U9']),
          got != wanted(OLD['U9']))


def rows_of_table(entry):
    found = re.findall(r'\bi == (\d+) \? (-?\d+)', text(entry))
    last = re.search(r'i == 30 \? -?\d+ : (-?\d+)', text(entry))
    return [int(v) for _row, v in found[:4]] + [int(last.group(1))] if last else [0] * 5


def quiet_seed(seed):
    """random_next (random.asm) from the state, 27 times: true when none of
    the numbers ends in two 0 bits, so that the loop over the 32 bits of a
    starport reaches the rows behind the table."""
    a, b, c = seed & 255, seed >> 8 & 255, seed >> 16
    for _ in range(27):
        carry = a >> 1 & 1
        c, carry = (c << 1 | carry) & 255, c >> 7
        b, carry = (b << 1 | carry) & 255, b >> 7
        top = (((a >> 2) - a - (1 - carry)) & 255) & 1
        a = top << 7 | a >> 1
        if not (a ^ b) & 3:
            return False
    return True


def u10():
    m = machine()
    types = m.symbol('_unit_types')
    place = [(types[0], types[1] + 90 * i + 0x2d) for i in range(27, 32)]
    rows = [struct.unpack('<h', m.read(*p, 2))[0] for p in place]
    check('U10: build_priority of the rows 27..31 is %s, as the table has it' % rows, rows == rows_of_table(TABLE['U10']))
    check('U10 rejection: v1.0\'s table has %s' % rows_of_table(OLD['U10']), rows != rows_of_table(OLD['U10']))

    # What the starport makes of it: choose, then request what was chosen.
    def starport(zero):
        """A function of the seed: best, random state after the choice, the
        answer of the request and the memory afterwards."""
        m = machine()
        types = m.symbol('_unit_types')
        if zero:
            for i in range(27, 32):
                m.write(types[0], types[1] + 90 * i + 0x2d, bytes(2))
        houses, structures, units = m.alloc(6 * 66 // 16 + 1), m.alloc(82 * 88 // 16 + 2), m.alloc(102 * 128 // 16 + 2)
        far(m, '_house_pool', houses)
        far(m, '_structure_pool', structures)
        far(m, '_unit_pool', units)
        m.write(houses, 0, struct.pack('<HHH', 0, 0, 1))        # house 0, in use
        building = bytearray(88)
        building[2], building[3] = 11, 0xff                     # a starport, nothing linked
        struct.pack_into('<H', building, 4, 3)                  # used and allocated
        m.write(structures, 0, bytes(building))
        start = bytes(m.uc.mem_read(0x10000, 0x90000))          # all but the low memory

        def run(seed):
            m.uc.mem_write(0x10000, start)
            m.write(*m.symbol('_random_generator_state'), struct.pack('<I', seed)[:3])
            best = m.call('_structure_choose_product', 0, structures)[0]
            state = m.read(*m.symbol('_random_generator_state'), 3)
            answer = m.call('_structure_request', 0, structures, best)[0]
            everything = bytearray(m.uc.mem_read(0x10000, 0x50000))
            for i in range(27, 32):                             # the rows themselves differ
                at = types[0] * 16 + types[1] + 90 * i + 0x2d - 0x10000
                everything[at:at + 2] = bytes(2)
            return best, state, answer, bytes(everything)
        return run

    real, zeroed = starport(False), starport(True)
    differ = same = 0
    answers = set()
    for seed in filter(quiet_seed, range(1, 1 << 24)):
        with_rows, without = real(seed), zeroed(seed)
        if with_rows[0] != without[0]:
            differ += 1
            same += with_rows[1:] == without[1:]
            answers.add(with_rows[2])
            if differ == 5:
                break
    print('     starport: %d seeds with another choice by the rows' % differ)
    check('U10: in those cases the random generator, the answer 1 and all memory after the request are the same',
          differ > 0 and same == differ and answers == {1})


def words_behind():
    m = v107.Machine()
    neighbours = m.symbol('_layout_neighbors')
    word = m.word(neighbours[0], neighbours[1] + 7 * 32)
    check('U11: the word behind layout_neighbors is %d' % word, word == 1 and ': 1)' in text(TABLE['U11']))
    check('U11 rejection: it is the first word of layout_sizes, not of the last row',
          m.symbol('_layout_sizes')[1] == neighbours[1] + 7 * 32 and word != m.word(neighbours[0], neighbours[1] + 6 * 32))


def u12():
    """structure_can_upgrade at upgrade_level 3 reads upgrade_campaign[3],
    which is the label_text of the next row: above any campaign number."""
    def answer(kind, patch=None):
        m = machine()
        types, block = m.symbol('_structure_types'), m.alloc(8)
        building = bytearray(88)
        building[2], building[8], building[0x4e] = kind, 1, 3      # an Atreides building at level 3
        m.write(block, 0, bytes(building))
        m.set_word(*m.symbol('_campaign_level'), 8)
        if patch is not None:
            m.set_word(types[0], types[1] + 96 * (kind + 1), patch)
        return m.call('_structure_can_upgrade', 0, block)[0]
    got = [answer(kind) for kind in range(19)]
    check('U12: structure_can_upgrade at upgrade_level 3 answers 0 for all 19 types, as the table\'s test does',
          got == [0] * 19 and 'upgrade_level < 3 &&' in text(TABLE['U12']))
    check('U12 rejection: with 1 as the next row\'s label_text it answers 1', answer(9, 1) == 1)


def u13():
    def number(value, fill):
        m = machine()
        segment, offset = m.symbol('_sprites')
        m.write(segment, offset + 355 * 4, fill)
        return m.call('_image_for_house', value, 1)
    m = v107.Machine()
    segment, offset = m.symbol('_sprites')
    behind = m.read(segment, offset + 355 * 4, 4)
    here = (segment - m.load) * 16 + offset
    after = sorted(s * 16 + o - here for s, o in m.publics.values() if s * 16 + o > here)
    check('U13: image_for_house(355) is null; the doubleword behind sprites is %s, the next public %d bytes on' % (
        behind.hex(), after[0]), behind == bytes(4) and number(355, bytes(4)) == (0, 0)
        and after[0] >= 356 * 4 and 'number > 354' in text(TABLE['U13']))
    check('U13 rejection: with a pointer there the routine takes it', number(355, struct.pack('<HH', 0, 0x9200))[1] == 0x9200)


def u14():
    m = machine()
    segment, start = m.symbol('_window_next_character')
    code = m.read(segment, start, 0x40)
    # character = lookahead; lookahead = second; second = 0
    found = re.search(rb'\xa0(..)\x88\x46.\xa0(..)\xa2(..)\xc6\x06(..)\x00', code, re.S)
    addresses = [struct.unpack('<H', g)[0] for g in found.groups()] if found else []
    behind = lambda a: len(a) == 4 and a[0] == a[2] and a[1] == a[3] == a[0] + 1
    check('U14: window_lookahead_second is the byte behind window_lookahead (DS:%s)' % ', DS:'.join(
        '%04X' % a for a in addresses[:2]), behind(addresses))
    check('U14 rejection: two bytes that do not follow each other are refused',
          bool(addresses) and not behind([addresses[0], addresses[1] + 1] * 2))


def u24():
    source = (ROOT / 'src/dune2-v107/game/gameinit.c').read_text(errors='replace')
    check('U24: gameinit.c puts the unit pool directly behind the map',
          re.search(r'map_records = \(Tile far \*\)buffer;\s*buffer \+= MAP_TILES \* sizeof\(Tile\);\s*.*\n?\s*'
                    r'buffer \+= unit_pool_initialize\(buffer\);', source) is not None)
    m = machine()
    block = m.alloc((0x4000 + 102 * 128) // 16 + 1, 0x5a)
    far(m, '_map_records', block)
    far(m, '_unit_pool', block, 0x4000)
    before = m.read(block, 0x4000, 256)
    m.call('_unit_pool_initialize', 0, 0)                       # as reset_game calls it
    check('U24: unit_pool_initialize(0) leaves the 256 bytes behind the map 0',
          m.read(block, 0x4000, 256) == bytes(256))
    check('U24 rejection: they were not 0 before', before != bytes(256))


def u1():
    stored = lambda source: {v.strip() for v in re.findall(
        r'(?:->|\.)(?:normal|selected|pressed)\s*=\s*([^;=]+);', source)}
    with tempfile.TemporaryDirectory() as folder:
        v107_tree.compose(Path(folder) / 'tree')
        values = set()
        for path in (Path(folder) / 'tree').rglob('*.c'):
            if path.name != 'menulist.c':           # its `selected` is a line of a text menu
                values.update(stored(path.read_text('latin-1')))
    allowed = {'WIDGET_DRAW_SPRITE', 'WIDGET_DRAW_ROUTINE', 'WIDGET_DRAW_TEXT', 'WIDGET_DRAW_NONE', 'mode'}
    check('U1: no file of v1.07 stores the tile kind in a widget (%s)' % ', '.join(sorted(values)),
          bool(values) and values <= allowed)
    check('U1 rejection: a statement that stores the tile kind is found',
          not stored('widget->normal = WIDGET_DRAW_TILE;') <= allowed)


# ---------------------------------------------------------------- vectors

def vectors(game):
    """The first 68 bytes of memory while the program of the folder runs in
    DOSBox: found as the place where vector 0 is CS:0174 of the program."""
    data = (game / 'DUNE2.EXE').read_bytes()
    needle = data[struct.unpack_from('<H', data, 8)[0] * 16 + 0x17d:][:0x43]    # C0, nothing relocated
    with tempfile.TemporaryDirectory() as folder:
        shutil.copytree(game, Path(folder) / 'C')
        conf = Path(folder) / 'c.conf'
        conf.write_text('[cpu]\ncycles=max\n[autoexec]\nmount c %s\nc:\nDUNE2.EXE\n' % (Path(folder) / 'C'))
        process = subprocess.Popen([DOSBOX, '-conf', str(conf)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                   env=dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy'))
        try:
            end, wait = time.time() + 180, 25
            while time.time() < end:
                time.sleep(wait)
                wait = 5
                memory = open('/proc/%d/mem' % process.pid, 'rb', buffering=0)
                for line in open('/proc/%d/maps' % process.pid):
                    a, b = [int(x, 16) for x in line.split()[0].split('-')]
                    if 'r' not in line.split()[1] or not 0x100000 <= b - a <= 0x4000000:
                        continue
                    try:
                        memory.seek(a)
                        block = memory.read(b - a)
                    except OSError:
                        continue
                    for hit in re.finditer(re.escape(needle), block):
                        for load in range(0x100, 0x2000):
                            base = hit.start() - 0x17d - 16 * load
                            if base >= 0 and struct.unpack_from('<HH', block, base) == (0x174, load):
                                return block[base:base + 68]
        finally:
            process.kill()
            process.wait()
    raise RuntimeError('the program of %s was not found in DOSBox' % game)


def absent_house(entry):
    """The bytes of the House that D3's replacement initializes."""
    body = re.search(r'absent = \{(.*?)\};', text(entry), re.S).group(1)
    values = [int(v.strip().rstrip('UL'), 0) for v in body.split(',')]
    widths = [2, 2, 2, 2, 2, 2, 2, 4, 2, 2, 2, 2, 2, 2, 4]     # House, +00 .. +1E
    return b''.join((v & (1 << 8 * w) - 1).to_bytes(w, 'little') for v, w in zip(values, widths))


def d3():
    if not Path(DOSBOX).is_file():
        print('NOT RUN: D3 (no DOSBox at %s)' % DOSBOX)
        not_run.append('D3')
        return
    seen = {key: vectors(game) for key, game in GAMES.items()}
    for key, table in (('v100', OLD), ('v107', TABLE)):
        record = absent_house(table['D3'])
        check('D3 %s: the record of the table is the first %d bytes of the vectors (INT 8 at %04X:%04X)' % (
            key, len(record), *struct.unpack_from('<HH', seen[key], 34)[:1], struct.unpack_from('<H', seen[key], 32)[0]),
            record == seen[key][:len(record)])
    check('D3 rejection: the record of v1.0 is not v1.07\'s memory',
          absent_house(OLD['D3']) != seen['v107'][:34])
    words = (b'GER', b'Normal', b'Ambush', b'Flee', b'Kamikaze', b'Staging')
    another = lambda memory: memory[:2] == struct.pack('<H', 0x174) and not memory.startswith(words)
    check('D7, D8, V2: the bytes at 0:0 are not a team action\'s name or "GER"', another(seen['v107']))
    check('D7, D8, V2 rejection: memory that reads "GER" is refused', not another(b'GER\0' + seen['v107'][4:]))


def main():
    missing = v107.missing() + ([] if (GAMES['v107'] / 'DUNE.PAK').is_file() else [str(GAMES['v107'])])
    if missing:
        print('NOT RUN: no %s' % ', '.join(missing))
        return 77
    for part in (v1, u1, u6, u7, u8, u9, u10, words_behind, u12, u13, u14, u24, d3):
        part()
    print('%d failures%s' % (len(failures), ', not run: ' + ', '.join(not_run) if not_run else ''))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
