#!/usr/bin/env python3
"""Tie the port to a recording of DOS and compare the screens.

  pin_replay.py [--version v107] REFERENCE OUT    one session
  pin_replay.py --build                           only build the program

REFERENCE is the folder of a recording made with dos_probe.py --log. The
program is the port with pin.c in it (build/dune2/pin); there the interrupts
of the timer, the keyboard and the mouse come where the original took them.
Nothing is taken from the session file but its files and its date; the keys
and clicks are those that the original got, in the same pass of the loop.

At each checkpoint the port writes its picture at the records around the one
at which the picture of DOS was taken, because the emulator shows a frame a
little after the program drew it. The smallest number of different pixels
counts, and OUT/result.json has it with the place in the recording and how
often the port was not where DOS was (late, lost, forced: see pin.c)."""
import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE), str(ROOT/'tools')]
SESSIONS = ROOT/'tests/dune2/play_session'
WORK = Path(os.environ.get('DUNE2_PIN_BUILD', ROOT/'build/dune2/pin'))
RECORD = 280
AROUND = range(-40, 9)
FRONT = 4*4096          # bytes in front of the map (dos_map_room)
ROW = 4*64
# The pinned program forks at every interrupt, and forty of its processes
# wait at a time. A fork and an end cost the more the more areas of private
# memory a process has; every shared library brings two or three. So this
# program has no sound device (on the virtual clock it is never opened) and
# its libraries are linked into it. The map of the link (dune2.map beside the
# program) tells what came from them: see library().
LEAN = ['-DCMAKE_DISABLE_FIND_PACKAGE_OpenAL=ON', '-DCMAKE_EXE_LINKER_FLAGS=-static -Wl,-Map=dune2.map']
# Counted on DOS, but the port gets the same done with other calls; and what the
# handlers of the keyboard and the mouse call: until dos_probe.py has found the
# handler of the mouse in a program that starts, its calls are counted too.
IGNORED = re.compile(r'''input_event_|driver_|timer_|audio_(engine|driver|effect|play)|file_|resource_|disk_''')
FILES = 'tile.c', 'math.c', 'savegame.c', 'loadgame.c'
WATCHED = '''clock_countdown mentat_deadline region_deadline region_next fame_deadline edit_deadline
audio_music_deadline unit_describe_deadline palette_223_deadline palette_255_deadline palette_239_deadline
view_text_deadline cursor_tick scroll_tick credit_deadline msg_deadline tick_house tick_power tick_starport
tick_reinforcement tick_missile tick_available image_stamp_next_time tick_unit_move tick_unit_rotate
tick_unit_blink tick_unit_target tick_unit_script tick_unit_frame tick_unit_deviation purchase_deadline
sequence_deadline effect_next'''.split()
STATIC = [('next_decay', 0x2e16), ('next_work', 0x2e1a), ('next_script', 0x2e1e), ('next_palace', 0x2e22),
          ('next_end_check', 0x578c), ('next_tick', 0x584e)]
READ = 'clock_ticks clock_ui_ticks clock_game_ticks clock_countdown mouse_x mouse_y'.split()
MARK = b'\xff\x03'

class Program:
    """The addresses of one version of the original (image segment, offset),
    from the map of its link and from its bytes."""
    def __init__(self, version='v100'):
        import dune2_version
        self.key = version
        found = dune2_version.get(version)
        self.dgroup, self.stubs = found.dgroup, found.stubs
        self.sources = list(reversed(found.sources))        # the later one wins
        self.exe = found.read()
        self.game = found.reference.parent if version == 'v107' else ROOT/'binaries/game-v1.0'
        self.map = ROOT/('build/original/%s/DUNE2.MAP' % version)
        self.port = WORK/('pinned' if version == 'v100' else 'pinned-'+version)/'dune2'
        self.public = {}
        for m in re.finditer(r'^ ([0-9A-F]{4}):([0-9A-F]{4})\s+(?:idle\s+)?(\S+)\s*$',
                             self.map.read_text(errors='replace'), re.M):
            self.public[m[3]] = int(m[1], 16), int(m[2], 16)
        self.header = 16*struct.unpack_from('<H', self.exe, 8)[0]
        # srand: MOV [state],AX and MOV [state+2],0
        self.rand_state = struct.unpack('<H', re.search(rb'\xa3(..)', self.code('_srand', 64), re.S)[1])[0]

    def code(self, name, size):
        segment, offset = self.public[name]
        at = self.header+16*segment+offset
        return self.exe[at:at+size]

    def data(self, name):
        return self.public[name][1]

    def bodies(self):
        """segment of the stub -> where the code of the overlay is in the file"""
        import dune2_structure
        found = {}
        for row in dune2_structure.parse(self.exe, None)['fbov']['directory_entries']:
            if row['kind'] == 'overlay_segment_header':
                begin, end = row['overlay_metadata']['code_file_range']
                found[row['overlay_metadata']['segment_paragraph']] = begin, end-begin
        return found

    def watched(self):
        """The moments at which something is due next, 4 bytes each: name,
        offset in DGROUP, offset in the variable of the port."""
        found = [(name, self.data('_'+name), 0) for name in WATCHED if '_'+name in self.public]
        face = self.data('_mentat')         # Face, mentscrn.c: 16 pointers stand in front
        found += [('mentat', face+64+k, 128+k) for k in (12, 16, 20)]
        if self.key == 'v100':              # static, so not in the map
            found += [(name, at, 0) for name, at in STATIC]
        return found


def build(version='v100'):
    os.environ['DUNE2_PORT_BUILD'] = str(WORK)
    options = ['-DDUNE2_PIN='+str(HERE/'pin.c'), '-DWINDOW=OFF', *LEAN]
    import program_check as program
    if version == 'v107':
        import program_v107_check as later
        tree = later.v107_tree.prepare(program.adaptations.translator())
        status, _, text = later.v107_tree.translate(tree, later.v107_tree.CONFIG)
        if status:
            raise SystemExit(text[-2000:])
        program.WORK, program.OPTIONS = WORK, options+['-DDUNE2_V107=ON']
        return keep_services(program.build(tree, 'pinned-v107', 'OFF'))
    tree = program.adaptations.prepare(program.adaptations.translator())
    program.adaptations.check_translation(tree, program.adaptations.config())
    program.OPTIONS = options
    return keep_services(program.build(tree, 'pinned', 'OFF'))


def functions(program):
    """(segment, offset) -> (file, name): the public ones from the map of the
    link, the others from the comments of the source."""
    found = {}
    replaced = [{p.relative_to(source) for p in source.rglob('*.*')} for source in program.sources[1:]]
    def files(kind):
        for k, source in enumerate(program.sources):
            for path in sorted(source.rglob(kind)):
                if not any(path.relative_to(source) in later for later in replaced[k:]):
                    # The places in a comment are those of the version of the folder.
                    yield path, k == len(program.sources)-1
    home = {}
    for path, own in files('*.c'):
        text = path.read_text(encoding='latin-1')
        for m in re.finditer(r'/\* \[([0-9A-F]{4}):([0-9A-F]{4})\]', text):
            begin = text.index('*/', m.end())
            name = re.search(r'^[A-Za-z_][^\n;=]*?(\w+)\(', text[begin:], re.M)
            if name and not re.search(r'^/\* \[', text[begin:begin+name.start()], re.M):
                home[name[1]] = path.name
                if own:
                    found[int(m[1], 16), int(m[2], 16)] = path.name, name[1]
    for path, own in files('*.asm'):
        text = path.read_text(encoding='latin-1')
        for m in re.finditer(r'^; \[([0-9A-F]{4}):([0-9A-F]{4})\][^\n]*?(\w+)\(', text, re.M):
            home[m[3]] = path.name
            if own:
                found[int(m[1], 16), int(m[2], 16)] = path.name, m[3]
    # A comment may still have the place of the older version.
    for place, (_, name) in list(found.items()):
        if program.public.get('_'+name, place) != place:
            del found[place]
    for name, place in program.public.items():
        if place[0] < program.dgroup:
            name = name.lstrip('_')
            found[place] = found.get(place, ('',))[0] or home.get(name, ''), name
    return found


def kept(function):
    """What a function finds in a program is the same for every session: keep
    it beside the built program, for as long as that and this file are older.
    Without it every session read the whole program anew (objdump, readelf,
    the instructions of the original)."""
    import functools
    import pickle

    @functools.wraps(function)
    def wrapped(program):
        port = Path(getattr(program, 'port', program))
        file = port.parent/('pin-%s.pickle' % function.__name__)
        if file.is_file() and file.stat().st_mtime > max(port.stat().st_mtime, Path(__file__).stat().st_mtime):
            return pickle.loads(file.read_bytes())
        found = function(program)
        new = file.with_name('%s.%d' % (file.name, os.getpid()))
        new.write_bytes(pickle.dumps(found))
        new.replace(file)
        return found
    return wrapped


def library(program):
    """The ranges of addresses that the link filled from the libraries of the
    system: [(first, behind)], in their order. Linked into the program they
    are no functions of the port: read, open and close of the C library are
    not what the original calls so. Without a map there are none (a program
    that loads its libraries has them undefined)."""
    path = Path(program).parent/'dune2.map'
    if not path.is_file():
        return []
    own = str(Path(program).parent.resolve())+'/'
    found = [(int(start, 16), int(start, 16)+int(size, 16))
             for start, size, file in re.findall(r'^[ \t]+(?:\S+[ \t]+)?(0x[0-9a-f]+)[ \t]+(0x[0-9a-f]+)[ \t]+(/\S+\.a\(\S+\))$',
                                                 path.read_text(errors='replace'), re.M)
             if not file.startswith(own) and int(size, 16)]
    return sorted(found)


@kept
def addresses(program):
    """name -> {file or '': address} of the functions in the program, and
    =name for the variables."""
    import bisect
    out = subprocess.run(['readelf', '-sW', str(program)], capture_output=True, text=True, check=True).stdout
    found, file = {}, ''
    foreign = library(program)
    firsts = [first for first, _ in foreign]
    for line in out.splitlines():
        part = line.split()
        if len(part) < 8:
            continue
        if part[3] in ('FUNC', 'OBJECT') and part[6] != 'UND':
            at = bisect.bisect_right(firsts, int(part[1], 16))-1
            if at >= 0 and int(part[1], 16) < foreign[at][1]:
                continue
        if part[3] == 'FILE':
            file = part[7]
        elif part[3] == 'FUNC' and part[6] != 'UND':
            local = file if part[4] == 'LOCAL' else ''
            found.setdefault(part[7].split('.')[0], {})[local] = int(part[1], 16)
        elif part[3] == 'OBJECT' and part[6] != 'UND':
            found.setdefault('='+part[7].split('.')[0], {})[file if part[4] == 'LOCAL' else ''] = int(part[1], 16)
    return found


@kept
def reads_dos(program):
    """name -> places of the instructions that read a clock or the pointer, for
    each function of the original; the two halves of a long count once."""
    import capstone
    decoder = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
    decoder.detail, decoder.skipdata = True, True
    where = {}
    for name in READ:
        for part in range(0, 4 if name.startswith('clock') else 2, 2):
            where[program.data('_'+name)+part] = name
    bodies = program.bodies()
    found, table = {}, functions(program)
    by = {}
    for segment, offset in table:
        by.setdefault(segment, []).append(offset)
    for segment, offsets in by.items():
        offsets.sort()
        begin, size = bodies.get(segment, (program.header+16*segment, 0x10000))
        for offset, after in zip(offsets, offsets[1:]+[min(size, offsets[-1]+0x2000)]):
            sites, last = [], None
            for op in decoder.disasm(program.exe[begin+offset:begin+after], offset):
                if op.mnemonic in ('ret', 'retf') and offset == offsets[-1]:
                    break
                if op.id == 0:
                    continue
                for operand in op.operands:
                    if operand.type != capstone.x86.X86_OP_MEM or operand.mem.base or operand.mem.index:
                        continue
                    name = where.get(operand.mem.disp & 0xffff)
                    if not name or operand.mem.segment not in (0, capstone.x86.X86_REG_DS):
                        continue
                    if op.mnemonic == 'mov' and operand is not op.operands[1] and op.operands[0].type == capstone.x86.X86_OP_MEM:
                        continue        # a write
                    if last and last[0] == name and last[2] != operand.mem.disp and op.address-last[1] < 14:
                        last = None     # the other half
                        continue
                    last = name, op.address, operand.mem.disp
                    sites.append((op.address+op.size, name))
            found[segment, offset] = sites
    return found


@kept
def reads_port(program):
    """address of a function -> its calls of host_service in the order of the
    source: the line, how many there are in that line, the place behind."""
    out = subprocess.run(['objdump', '-d', '--no-show-raw-insn', str(program)], capture_output=True, text=True, check=True).stdout
    found, function = {}, None
    behind = False
    for line in out.splitlines():
        head = re.match(r'^([0-9a-f]+) <(\S+)>:', line)
        if head:
            if '.' not in head[2]:
                function = int(head[1], 16)
            continue
        at = re.match(r'^\s*([0-9a-f]+):', line)
        if at and behind:
            found.setdefault(function, []).append(int(at[1], 16))
        behind = bool(at and 'call' in line and '<host_service>' in line)
    sites = [site for group in found.values() for site in group]
    lines = subprocess.run(['addr2line', '-e', str(program)], input='\n'.join('%#x' % (site-1) for site in sites),
                           capture_output=True, text=True, check=True).stdout.splitlines()
    asked = json.loads((program.parent/'services.json').read_text())
    number = {}
    for site, text in zip(sites, lines):
        place = re.match(r'(.*):(\d+)', text)
        number[site] = (int(place[2]), asked.get(place[1], {}).get(place[2], 1)) if place else (0, 1)
    return {function: sorted((*number[site], site) for site in group) for function, group in found.items()}


def keep_services(program):
    """services.json beside the program: file and line -> calls of
    host_service that the translator put in. The next build overwrites the
    translated files."""
    out = subprocess.run(['readelf', '--debug-dump=info', '--dwarf-depth=1', str(program)], capture_output=True, text=True, check=True).stdout
    found = {}
    for name, folder in re.findall(r'DW_AT_name\s*:.*?(\S+)\n(?:.*\n)??.*DW_AT_comp_dir\s*:.*?(\S+)\n', out):
        path = Path(folder)/name
        if path.is_file():
            table = {}
            line = 0
            for text in path.read_text(encoding='latin-1').splitlines():
                line += 1
                here = re.match(r'#line (\d+)', text)
                if here:
                    line = int(here[1])-1
                elif 'host_service()' in text:
                    table[line] = table.get(line, 0)+text.count('host_service()')
            if table:
                found[str(path)] = table
    (Path(program).parent/'services.json').write_text(json.dumps(found))
    return program


def reads(program, table, where):
    """Pair them up. Two dictionaries: the place behind a call in the port ->
    how many reads are in front of it in the source; the function of the
    original -> the places of its reads. Functions are left out where the
    numbers are not the same."""
    sites, places = {}, {}
    port = reads_port(program.port)
    for key, found in reads_dos(program).items():
        group = port.get(find(where, table[key][1], table[key][0]), [])
        if not found or not group:
            continue
        # gcc makes one call of two, or two of one: go by the lines.
        order, base = {}, 0
        for line, count in sorted({(line, count) for line, count, _ in group}):
            same = [site for at, _, site in group if at == line]
            if len(same) > count > 1:
                break
            order.update((site, base+min(k, count)) for k, site in enumerate(same, 1))
            base += count
        if base != len(found) or len(order) != len(group):
            if len(group) != len(found):
                continue
            order = {site: k for k, (*_, site) in enumerate(group, 1)}
        sites.update(order)
        places[key] = [place for place, _ in found]
    return sites, places


def find(where, name, file):
    at = where.get('dune2_main' if name == 'main' else name, {})
    return at.get('') or next((v for f, v in at.items() if Path(f).stem == Path(file).stem), 0)


class Log:
    def __init__(self, reference):
        self.data = (reference/'log.bin').read_bytes()
        self.count = len(self.data)//RECORD
        info = json.loads((reference/'log.json').read_text())
        self.load, self.starts, self.overlays, self.traps, self.watched = (
            info[k] for k in ('load', 'starts', 'overlays', 'traps', 'watched'))
        self.called = (reference/'calls.bin').read_bytes()

    def ticks(self, i):
        return struct.unpack_from('<I', self.data, i*RECORD+0x2c)[0]

    def clocks(self, i):
        return struct.unpack_from('<3I', self.data, i*RECORD+0x2c)

    def random(self, i):
        rand = struct.unpack_from('<I', self.data, i*RECORD+0x38)[0]
        return rand, struct.unpack_from('<I', self.data, i*RECORD+0x3c)[0] & 0xffffff

    def calls(self, i):
        return struct.unpack_from('<I', self.data, i*RECORD+0x50)[0]

    def pointer(self, i):
        return struct.unpack_from('<2h', self.data, i*RECORD+0x40)

    def kind(self, i):
        return struct.unpack_from('<H', self.data, i*RECORD+2)[0]

    def registers(self, i):
        return struct.unpack_from('<4H', self.data, i*RECORD+0x44)

    def chain(self, i):
        """Segment and offset, innermost first; the interrupted place first."""
        word = struct.unpack_from('<22H', self.data, i*RECORD)
        places = [(word[3], word[2])]+[(word[k+1], word[k]) for k in range(6, 22, 2)]
        return [place for place in places if place != (0, 0)]

    def nested(self, i):
        """A tick that came while the handler of the mouse was at work: the
        record of the mouse has the place in the program."""
        if self.kind(i) == 8 and i and self.kind(i-1) == 0x33 and self.calls(i) == self.calls(i-1):
            outer = self.chain(i-1)[1:4]
            chain = self.chain(i)
            if len(outer) == 3 and any(chain[k:k+3] == outer for k in range(1, len(chain)-2)):
                return i-1
        return i


class Names:
    """The names of the places of a recording."""
    def __init__(self, log, program):
        self.log, self.program = log, program
        self.table = functions(program)
        self.by = {}
        for segment, offset in self.table:
            self.by.setdefault(segment, []).append(offset)
        for offsets in self.by.values():
            offsets.sort()
        self.lay, self.next = {}, 0
        self.bodies = program.bodies()

    def advance(self, i):
        """The overlays as they lay at record i. The probe looks only now and
        then, so a change can have come a few records earlier or later than
        it says: settle."""
        moves = self.log.overlays
        while self.next < len(moves) and moves[self.next][0] <= i:
            _, stub, now = moves[self.next]
            self.lay = {k: v for k, v in self.lay.items() if v != stub}
            if now:
                self.lay[now] = stub
            self.next += 1

    def settle(self, i, stack):
        """Of the overlays that lay at a segment about record i, take the one
        that has a call in front of the return address."""
        for inner, (segment, offset) in zip(stack, stack[1:]):
            near = [stub for at, stub, now in self.log.overlays[max(self.next-40, 0):self.next+40]
                    if now == segment and abs(at-i) <= 6]
            if near:
                here = [self.lay[segment]] if segment in self.lay else []
                best = max(here+near, key=lambda stub: self.returns(stub, offset, inner))
                if self.returns(best, offset, inner):
                    self.lay[segment] = best

    def returns(self, stub, offset, inner):
        """2: behind a call of the inner function, 1: behind a call, 0: not."""
        begin, size = self.bodies.get(stub, (0, 0))
        if not 5 <= offset < size:
            return 0
        code = self.program.exe[begin+offset-5:begin+offset]
        if code[0] == 0x9a:
            called = self.key(*inner)
            return 1+bool(called and called[1] == struct.unpack_from('<H', code, 1)[0])
        return int(code[2] == 0xe8 or any(code[k] == 0xff and code[k+1] >> 3 & 7 in (2, 3) for k in (1, 2, 3)))

    def number(self, segment, offset):
        """One number for the instruction, wherever its overlay lies."""
        return (self.lay.get(segment, segment) << 16 | offset) & 0xffffffff

    def key(self, segment, offset):
        image = segment-self.log.load
        if segment in self.lay:
            image = self.lay[segment]
        elif not 0 <= image < self.program.dgroup:
            return None
        if image == segment-self.log.load and image >= self.program.stubs[0]:
            return None     # the overlay is out; the manager put its stub in
        offsets = [o for o in self.by.get(image, []) if o <= offset]
        return (image, offsets[-1]) if offsets else None

    def name(self, segment, offset):
        return self.table.get(self.key(segment, offset))


def front(reference, program, load, name):
    """The 16 KB that stood in front of the map at a checkpoint, from the memory
    of DOS that was kept there; the offset wraps in the segment of the map.
    None before the game has made its map."""
    path = reference/'memory'/(name+'.bin')
    if not path.is_file():
        return None
    memory = path.read_bytes()
    segment, offset = program.public['_map_records']
    offset, segment = struct.unpack_from('<HH', memory, 16*(load+segment)+offset)
    bank = memory[16*segment:16*segment+0x10000]
    found = b''.join(bank[at & 0xffff:(at & 0xffff)+4] for at in range(offset-FRONT, offset, 4))
    if found[-4:] != b'\x78\x56\x34\x12':
        return None
    # In v1.0 the text of the scenario stands there while it is read, and the
    # program itself writes into it: a wall in row 0 takes a letter above it
    # for a wall and joins it to itself (wall_connect; "Harkonnen" became
    # "Harkonn'n"). The port shall do that too, so it gets the last row as the
    # file has it.
    pak = program.game/'SCENARIO.PAK'
    files = pak.read_bytes() if pak.is_file() else b''
    at = files.find(found[-40:-8])
    return found if at < ROW-40 else found[:-ROW]+files[at+40-ROW:at+36]+found[-4:]


def lists(reference, out, program):
    """Write OUT/listN.txt for each start of the program."""
    log = Log(reference)
    names = Names(log, program)
    where = addresses(program.port)
    sites, places = reads(program, names.table, where)
    observed = json.loads((reference/'observed.json').read_text())
    # Between two checkpoints the memory in front of the map is taken from the
    # later one: a mission is loaded shortly before the first picture of its
    # briefing (chosen_N), and what is read for it still stands there then.
    pictures, fronts = {}, {}
    order = sorted(observed, key=lambda name: observed[name]['record'])
    for name, after in zip(order, order[1:]+order[-1:]):
        here = observed[name]['record']
        if any(here < start <= observed[after]['record'] for start in log.starts):
            after = name
        found = front(reference, program, log.load, after)
        number = '' if found is None else ' %d' % fronts.setdefault(found, len(fronts))
        for k in AROUND:
            pictures.setdefault(max(here+k, 0), []).append(
                '%s.%d%s' % (name, k-AROUND[0], '' if k else number))
    (out/'front.bin').write_bytes(b''.join(fronts))
    starts = log.starts+[log.count]
    unknown = {}
    table = []
    for name, _, offset in log.watched:
        table.append('V %#x %s' % (next(iter(where['='+name].values()))+offset, name))
    for number, (segment, offset, name, _) in enumerate(log.traps):
        address = find(where, name, names.table[segment, offset][0])
        if not address:
            raise ValueError('not in the port: '+name)
        other = IGNORED.match(name) or names.table[segment, offset][0] in FILES
        table.append('I %d' % number if other else 'F %#x %d %s' % (address, number, name))
    table += ['R %#x %d' % item for item in sorted(sites.items())]
    for run, (first, last) in enumerate(zip(starts, starts[1:]), 1):
        # The run begins behind the mark that PINLOG.COM made.
        begin = 2*log.calls(first)
        while log.called[begin-2:begin] != MARK:
            begin -= 2
        end = 2*log.calls(last-1)+2*1000
        (out/('calls%d.bin' % run)).write_bytes(log.called[begin:end])
        # srand is called once, long before the first number is drawn.
        lines = table+['S %#x' % next((log.random(i)[0] for i in range(first, last) if log.random(i)[0] != 1), 1)]
        for i in range(first, last):
            names.advance(i)
            lines += ['P '+name for name in pictures.get(i, [])]
            kind = log.kind(i)
            chain = []
            stack = log.chain(log.nested(i))
            names.settle(i, stack)
            for place in stack:
                known = names.name(*place)
                address = find(where, known[1], known[0]) if known else 0
                if known and not address:
                    unknown[known[1]] = unknown.get(known[1], 0)+1
                seen = places.get(names.key(*place))
                chain.append('%#x' % address if seen is None or not address else
                             '%#x:%d' % (address, sum(at <= place[1] for at in seen)))
            rand, second = log.random(i)
            inner = names.name(*stack[0])
            if inner and inner[1] in ('rand', 'random_next'):
                rand, second = (1, second) if inner[1] == 'rand' else (rand, 0x1000000)
            watched = ' '.join(map(str, struct.unpack_from('<%dI' % len(log.watched), log.data, i*RECORD+0x58)))
            head = '%d %s %d %#x %#x %d %d %d %s' % (names.number(*stack[0]), watched, log.calls(i)-begin//2, rand, second, *log.pointer(i), len(chain), ' '.join(chain))
            if kind == 8:
                lines.append('T %s %d %d %d' % (head, *log.clocks(i)))
            elif kind & 255 == 9:
                lines.append('K %s %d' % (head, kind >> 8))
            elif kind == 0x33:
                _, buttons, x, y = log.registers(i)
                lines.append('M %s %d %d %d' % (head, x//2, y, buttons))
        lines.append('E')
        (out/('list%d.txt' % run)).write_text('\n'.join(lines)+'\n')
    (out/'unknown.json').write_text(json.dumps(unknown, indent=1)+'\n')
    return len(log.starts), observed


# The ways that the sessions went (pin.c): a run follows the one of the run before, and searches only where
# that does not fit any more. A result that is not clean is never one of a known way: see play().
WAYS = Path(os.environ.get('DUNE2_SHARED', ROOT/'build/dune2/shared'))/'pin-ways'


def play(program, session, reference, out, trace=False, change=None, ways=None):
    """ways: 'no' plays without the known way, for the whole search."""
    keep = WAYS/program.key/session.stem
    known = keep.is_dir() and not change and not trace and (ways or os.environ.get('DUNE2_PIN_WAYS')) != 'no'
    result = play_once(program, session, reference, out, trace, change, keep if known else None)
    if known and not clean(result):
        # The way may be the reason: only the whole search says what is wrong.
        print('%s: not clean on the known way, searched again' % session.stem, file=sys.stderr)
        result = play_once(program, session, reference, out, trace, change, None)
    if not change and not trace and clean(result):
        new = keep.with_name('%s.%d' % (keep.name, os.getpid()))
        shutil.rmtree(new, ignore_errors=True)
        new.mkdir(parents=True)
        for path in out.glob('way*.bin'):
            path.replace(new/path.name)
        shutil.rmtree(keep, ignore_errors=True)
        try:
            new.replace(keep)
        except OSError:             # another run put its own there
            shutil.rmtree(new, ignore_errors=True)
    for path in out.glob('way*.bin'):
        path.unlink()
    return result


def clean(result):
    """Nothing that pin_check.py finds wrong."""
    return (all(run and not any(run[k] for k in ('late', 'lost', 'other', 'unlike')) for run in result['runs']) and
            all(row['pixels'] == 0 or row.get('half') == 0 for name, row in result['screens'].items()
                if name not in result['ended']) and not any(result['files'].values()))


def play_once(program, session, reference, out, trace, change, ways):
    import dune2_play_session as tool
    shutil.rmtree(out, ignore_errors=True)
    (out/'game').mkdir(parents=True)
    (out/'frames').mkdir()
    script, _ = tool.load_script(session)
    for name, data in tool.extra_files(session.resolve(), script).items():
        (out/'game'/name).write_bytes(data)
    runs, observed = lists(reference, out, program)
    if change:
        change(out)
    messages = ''
    changes = between_runs(script)
    for run in range(1, runs+1):
        for name, chunk, offset, new in changes.get(run, []):
            data = bytearray((out/'game'/name).read_bytes())
            begin = next(at for n, at, _ in tool.saved_chunks(bytes(data)) if n == chunk)+offset
            data[begin:begin+len(new)//2] = bytes.fromhex(new)
            (out/'game'/name).write_bytes(data)
        env = dict(os.environ, DUNE2_PIN_LOG=str(out/('list%d.txt' % run)), DUNE2_PIN_OUT=str(out/'frames'),
                   DUNE2_PIN_CALLS=str(out/('calls%d.bin' % run)), DUNE2_PIN_FRONT=str(out/'front.bin'))
        env['DUNE2_PIN_WAY_OUT'] = str(out/('way%d.bin' % run))
        if ways:
            env['DUNE2_PIN_WAY'] = str(ways/('way%d.bin' % run))
        if trace:
            env['DUNE2_PIN_TRACE'] = str(out/('trace%d.txt' % run))
        done = subprocess.run([str(program.port), '--headless', '--virtual-clock', '--clock',
                               script.get('clock', '1992-12-01 12:00:00'), '--saves', str(out/'game'),
                               '--script', str(empty_script(out)), str(program.game)],
                              stdin=subprocess.DEVNULL, capture_output=True, text=True, env=env)
        (out/('run%d.txt' % run)).write_text(done.stdout[-20000:]+done.stderr[-2000000:]+'\nstatus %d\n' % done.returncode)
        messages += done.stderr
    counts = {m[1]: dict((k, int(v)) for k, v in zip(*[iter(m[2].split())]*2)) for m in
              re.finditer(r'^pin (\S+) (record .*)', messages, re.M)}
    result = {'screens': screens(reference, out, observed, counts),
              'ended': [point['name'] for point in script['checkpoints'] if point.get('exit')],
              'files': files(reference/'game', out/'game'),
              'runs': [counts.get('end', counts.get('exit')) for counts in (ends(out/('run%d.txt' % run)) for run in range(1, runs+1))]}
    (out/'result.json').write_text(json.dumps(result, indent=1)+'\n')
    return result


def ends(path):
    return {m[1]: dict((k, int(v)) for k, v in zip(*[iter(m[2].split())]*2)) for m in
            re.finditer(r'^pin (\S+) (record .*)', path.read_text(), re.M)}


def screens(reference, out, observed, counts):
    """For each checkpoint the smallest number of pixels that differ, at which
    record, and how many are neither those of one record nor of the next: the
    emulator can have shown a picture half drawn."""
    from PIL import Image, ImageChops
    result = {}
    def differing(want, path):
        red, green, blue = ImageChops.difference(want, Image.open(path).convert('RGB')).split()
        return ImageChops.lighter(ImageChops.lighter(red, green), blue).point(lambda v: 255 if v else 0)
    def number(mask):
        return mask.histogram()[255]
    for name in observed:
        # The picture of the game is the upper left quarter of the frame.
        want = Image.open(reference/'frames'/(name+'.png')).convert('RGB').crop((0, 0, 320, 200))
        # NAME.k is what the port shows at record k, NAME.kh the same soon
        # after it with the pointer hidden, as it is while the game draws.
        paths = [out/'frames'/('%s.%d%s.ppm' % (name, k, h)) for k in range(len(AROUND)) for h in ('', 'h')]
        masks = {k: differing(want, path) for k, path in enumerate(paths) if path.is_file()}
        if not masks:
            result[name] = dict(pixels=None)
            continue
        best = min(masks, key=lambda k: (number(masks[k]), k))
        half = [number(ImageChops.darker(masks[a], masks[b])) for a, b in zip(masks, list(masks)[1:])]
        result[name] = dict(pixels=number(masks[best]), half=min(half, default=None), at=best//2+AROUND[0],
                            box=masks[best].getbbox(), counts=counts.get('%s.%d' % (name, best//2)))
        for k, path in enumerate(paths):    # the others are many
            if k != best:
                path.unlink(missing_ok=True)
    return result


# What save_pc makes of a record without a script program (a slab): the
# original reads the address of the program from 0000:0004, where the vector
# of interrupt 1 is, 0070:0008 in DOSBox. The port writes 0.
NO_PROGRAM = -(0x00700008)//2 & 0xffffffff
# Where a saved record has the script position (Script.instruction, 4 bytes).
POSITION = {'UNIT': (0x12, 128), 'BLDG': (0x12, 88), 'TEAM': (0x1e, 83)}


def files(dos, port):
    """name -> where the files that DOS and the port have written differ."""
    import dune2_play_session as tool
    found = {}
    for path in sorted(port.iterdir()):
        a = (dos/path.name).read_bytes() if (dos/path.name).is_file() else None
        b = path.read_bytes()
        if a is None:
            found[path.name] = ['not in DOS']
        elif not path.name.startswith('_SAVE'):
            found[path.name] = [] if a == b else ['%#x' % i for i in range(max(len(a), len(b))) if a[i:i+1] != b[i:i+1]]
        else:
            found[path.name] = saved(tool.saved_chunks(a), a, tool.saved_chunks(b), b)
    return found


def saved(chunks, a, others, b):
    """The differences of two saved games but one: save_pc makes of an idle
    script (instruction null) minus the address of the program, half of it;
    that has the segment at which the memory of DOS lay. NO_PROGRAM likewise."""
    if [(name, size) for name, _, size in chunks] != [(name, size) for name, _, size in others]:
        return ['the chunks']
    found = []
    for (name, at, size), (_, to, _) in zip(chunks, others):
        place, record = POSITION.get(name, (0, 0))
        skip = set()
        for k in range(0, size if record else 0, record or 1):
            x, y = (struct.unpack_from('<I', data, begin+k+place)[0] for data, begin in ((a, at), (b, to)))
            if x >> 16 and y >> 16 and not (x ^ y) & 0x7fff or (x, y) == (NO_PROGRAM, 0):
                skip.update(range(k+place, k+place+4))
        found += ['%s+%#x' % (name, i) for i in range(size) if a[at+i] != b[to+i] and i not in skip]
    return found


def between_runs(script):
    """run -> what the session changes in saved games before it."""
    found, run = {}, 1
    for point in script['checkpoints']:
        for kind, *args in point.get('actions', []):
            if kind == 'patch_saved':
                found.setdefault(run, []).append(args)
        run += bool(point.get('exit'))
    return found


def empty_script(out):
    path = out/'script.txt'
    path.write_text('wait 100000\n')
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build', action='store_true')
    parser.add_argument('--version', default='v100')
    parser.add_argument('--trace', action='store_true')
    parser.add_argument('--session')
    parser.add_argument('reference', nargs='?', type=Path)
    parser.add_argument('out', nargs='?', type=Path)
    args = parser.parse_args()
    if args.build:
        print(build(args.version))
        return 0
    session = SESSIONS/((args.session or args.reference.resolve().parent.name)+'.json')
    result = play(Program(args.version), session, args.reference, args.out, args.trace)
    for name, row in result['screens'].items():
        print('%-18s %s' % (name, ' '.join('%s=%s' % item for item in row.items())))
    for name, row in result['files'].items():
        print('%-18s %s' % (name, ' '.join(row) or 'equal'))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
