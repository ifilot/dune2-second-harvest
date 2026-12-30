"""Borland's assembly listing of every C file of the game, checked against
the code of the original DUNE2.EXE.

For questions that the compiled code answers and no model has to: in which
order a statement evaluates its operands, what a function leaves in AX.

  python3 tools/dune2_port_asm.py --build
      Takes the folders of the whole-program proof (python3
      make original: every C file
      with its headers and the options it is compiled with, and a relink
      that is identical to the original), compiles each file once more with
      the same options and -S, and keeps NAME.ASM in build/port/asm/ROWnnn.
  python3 tools/dune2_port_asm.py --check
      Compares each listing with the bytes of the original program: the
      module's code is decoded with Capstone one instruction per instruction
      of the listing (data words of the listing are stepped over), and the
      mnemonics must be equal and the lengths must add up to the module's
      size. This shows that the listing is the original code.
  python3 tools/dune2_port_asm.py FILE.c LINE [LINE2]
      The instructions of the statement that begins at that source line
      (Borland names the last line of a statement), or of those lines.
  python3 tools/dune2_port_asm.py --carry
      Makes v1.07's table (adaptations-v107.json) from v1.0's: an entry is
      taken over where v1.07 has the same statement and its listing the
      same instructions for it.
  --version v107 with the commands above and below: v1.07 (its proof
      folder is build/original/v107, its table
      src/native/dos/adaptations-v107.json).
  python3 tools/dune2_port_asm.py --entry FILE.c LINE KIND ORDER EVIDENCE
      Writes what was read there into the table order_sites of
      src/native/dos/adaptations.json, with the hash of the statement.

The listing names the source line of every instruction (-y).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LINK = ROOT / 'build/original/v100'
OUT = ROOT / 'build/port/asm'
ROOTS = [ROOT / 'src/dune2']
VERSION = 'v100'


def select(version):
    """Makes v1.07 the program that the functions below work on: its
    proof folder (make original), its listings and its sources."""
    global LINK, OUT, ROOTS, VERSION
    if version == 'v107':
        LINK = ROOT / 'build/original/v107'
        OUT = ROOT / 'build/port/asm-v107'
        ROOTS = [ROOT / 'src/dune2-v107', ROOT / 'src/dune2']
        VERSION = version


def source_path(source):
    """The file of a source name: of the first source folder that has it."""
    return next(folder / source for folder in ROOTS if (folder / source).is_file())


def machine():
    """The original program of the selected version, loaded with its overlays."""
    sys.path.insert(0, str(ROOT / 'tools'))
    from dune2_port_emu_overlay import OverlayMachine
    if VERSION == 'v100':
        return OverlayMachine(map=str(LINK / 'DUNE2.MAP'))
    import dune2_reference
    import dune2_version
    version = dune2_version.get(VERSION)
    version.read(None)
    saved = dune2_reference.reference_file, dune2_reference.ORIGINAL
    dune2_reference.reference_file, dune2_reference.ORIGINAL = lambda given: given, version.pin
    try:
        return OverlayMachine(version.reference_path(None), str(LINK / 'DUNE2.MAP'))
    finally:
        dune2_reference.reference_file, dune2_reference.ORIGINAL = saved
CONFIG = ('[sdl]\nfullscreen=false\noutput=surface\n[dosbox]\nmemsize=16\n'
          '[cpu]\ncore=normal\ncputype=386\ncycles=max\n[mixer]\nnosound=true\n')


def rows(link=None):
    link = link or LINK
    """{row name: (options, DOS file name)} from the batch files of the build."""
    found = {}
    for batch in sorted(link.glob('C*.BAT')):
        for line in batch.read_text(errors='replace').splitlines():
            match = re.match(r'bcc (.*) -c -IC:\\BC\\INCLUDE -o(\w+)\.OBJ (\S+\.C) ', line)
            if match:
                found[match.group(2)] = (match.group(1), match.group(3))
    return found


def sources(link=None):
    """{path of the C file relative to its source folder: row name}."""
    link = link or LINK
    by_name = {}
    for folder in ROOTS:
        for path in folder.rglob('*.c'):
            by_name.setdefault(path.name.upper(), []).append(path)
    result = {}
    for row, (_options, name) in rows(link).items():
        text = (link / row / name).read_bytes()
        same = [p for p in by_name.get(name, []) if p.read_bytes() == text]
        if same:
            result[str(same[0].relative_to(next(f for f in ROOTS if f in same[0].parents)))] = row
    return result


def build(link=None, out=None):
    link, out = link or LINK, out or OUT
    toolchain = Path(os.environ.get('DOS_TOOLCHAIN', '../msdos-kakuro/buildenv'))
    dosbox = os.environ.get('DOSBOX', '/usr/bin/dosbox')
    library_path = os.environ.get('DOSBOX_LIBRARY_PATH', '/usr/lib/x86_64-linux-gnu')
    out.mkdir(parents=True, exist_ok=True)
    lines = ['@echo off', r'path C:\BC\BIN', 'D:']
    for row, (options, name) in sorted(rows(link).items()):
        folder = out / row
        if folder.exists():
            shutil.rmtree(folder)
        folder.mkdir()
        for path in (link / row).iterdir():
            if path.suffix in ('.C', '.H'):
                shutil.copyfile(path, folder / path.name)
        # -B (through the assembler) makes an object file even with -S.
        options = ' '.join(word for word in options.split() if word != '-B')
        lines += ['cd ' + row, r'bcc %s -S -IC:\BC\INCLUDE %s > S.TXT' % (options, name), 'cd ..']
    (out / 'RUN.BAT').write_text('\r\n'.join(lines + ['exit', '']), newline='')
    (out / 'dosbox.conf').write_text(CONFIG)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', LD_LIBRARY_PATH=library_path)
    done = subprocess.run([dosbox, '-conf', str(out / 'dosbox.conf'), '-c', 'mount c "%s"' % toolchain.resolve(),
                           '-c', 'mount d "%s"' % out, '-c', 'D:', '-c', 'RUN.BAT', '-c', 'exit'], env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=3000)
    (out / 'RUN.LOG').write_bytes(done.stdout)
    made = [row for row, (_o, name) in rows(link).items() if (out / row / (name[:-2] + '.ASM')).exists()]
    print('%d of %d listings made in %s' % (len(made), len(rows(link)), out))
    return len(made) == len(rows(link))


SAME = {'jz': 'je', 'jnz': 'jne', 'jc': 'jb', 'jnae': 'jb', 'jnb': 'jae', 'jnc': 'jae', 'jna': 'jbe',
        'jnbe': 'ja', 'jnge': 'jl', 'jnl': 'jge', 'jng': 'jle', 'jnle': 'jg', 'jpe': 'jp', 'jpo': 'jnp',
        'sal': 'shl', 'xlat': 'xlatb', 'lcall': 'call', 'ljmp': 'jmp', 'retf': 'ret', 'repz': 'rep',
        'repe': 'rep', 'repnz': 'repne', 'pushf': 'pushf', 'popf': 'popf', 'iret': 'iret', 'wait': 'fwait',
        'cwde': 'cbw', 'cdq': 'cwd', 'pusha': 'pushaw', 'popa': 'popaw', 'pushfw': 'pushf', 'popfw': 'popf', 'iretw': 'iret'}
PREFIXES = ('rep', 'repe', 'repz', 'repne', 'repnz', 'lock')


def same(mnemonic):
    mnemonic = mnemonic.lower()
    return SAME.get(mnemonic, mnemonic)


class Listing:
    """The code of one listing: items ('insn', mnemonic, text, line, function)
    and ('data', bytes), in the order of the code segment; procs: the item
    index at which each function starts."""

    def __init__(self, path):
        self.path = Path(path)
        self.items, self.procs, self.publics = [], {}, set()
        self.segment = None         # the name of the code segment
        segment = function = None
        line = 0
        for raw in self.path.read_text(encoding='latin-1').splitlines():
            text = raw.split(';')[0].strip() if "'" not in raw else raw.strip()
            if raw.lstrip().startswith(';') or not text:
                continue
            words = text.split()
            if len(words) >= 2 and words[1] == 'segment':
                segment = words[0]
                if segment.endswith('_TEXT') and self.segment is None:
                    self.segment = segment
                continue
            if len(words) >= 2 and words[1] == 'ends':
                segment = None
                continue
            if words[0] == 'public':
                self.publics.add(words[1])
                continue
            if words[0] == '?debug':
                if words[1] == 'L':
                    line = int(words[2])
                continue
            if segment is None or not segment.endswith('_TEXT'):
                continue
            if len(words) >= 2 and words[1] == 'proc':
                function = words[0]
                self.procs[function] = len(self.items)
                continue
            if len(words) >= 2 and words[1] in ('endp', 'label', 'equ', '='):
                continue
            if words[0] in ('assume', 'extrn', 'even', 'org', 'end', 'group') or words[0].endswith(':'):
                if words[0].endswith(':') and len(words) > 1:
                    words = words[1:]
                else:
                    continue
            if words[0] in ('db', 'dw', 'dd'):
                count = len(text.split(None, 1)[1].split(','))
                self.items.append(('data', count * {'db': 1, 'dw': 2, 'dd': 4}[words[0]]))
                continue
            mnemonic = words[0].lower()
            if mnemonic in PREFIXES and len(words) > 1:
                mnemonic += ' ' + words[1].lower()
            self.items.append(('insn', mnemonic, text, line, function))

    def lines(self, first, last=None):
        last = first if last is None else last
        return [item for item in self.items if item[0] == 'insn' and first <= item[3] <= last]


def listing(source, link=None, out=None):
    """The listing of a C file given by its path under src/dune2."""
    link, out = link or LINK, out or OUT
    row = sources(link)[source]
    return Listing(out / row / (rows(link)[row][1][:-2] + '.ASM'))


INVERSE = {'je': 'jne', 'jb': 'jae', 'jbe': 'ja', 'jl': 'jge', 'jle': 'jg', 'jp': 'jnp', 'js': 'jns', 'jo': 'jno'}
INVERSE.update({b: a for a, b in list(INVERSE.items())})


def modules(machine, map_path):
    """{segment name: (linear address of the module's code, its size)} for
    the resident modules and the loaded overlays."""
    found = {}
    stubs = {overlay.stub_seg: overlay for overlay in machine.overlays.values()}
    for line in Path(map_path).read_text(errors='replace').splitlines():
        match = re.match(r'\s*([0-9A-F]{5})H ([0-9A-F]{5})H ([0-9A-F]{5})H (\S+)\s+(\S+)\s*$', line)
        if not match:
            continue
        start, size, name, kind = int(match.group(1), 16), int(match.group(3), 16), match.group(4), match.group(5)
        if kind == 'CODE':
            found[name] = (machine.load * 16 + start, size)
        elif kind == 'STUBSEG':
            overlay = stubs[machine.load + (start >> 4)]
            found[name] = (overlay.code_seg * 16, overlay.code_size)
    return found


def check_listing(machine, decoder, found, base, size):
    """Compares a listing with the loaded program, from the start of the
    module's code. Each instruction of the listing must be the next one
    of the program, each public function must stand where the map has it,
    and the lengths must add up to the module's size. Returns
    (instructions, message or None). Three things differ by rule: a far
    call within the module is push cs, call near in the object file, or
    nop, push cs, call near where TLINK made it so; a conditional jump over
    a jump of the listing is one jump with the opposite condition where the
    target is near; TASM leaves a nop behind a short forward jump."""
    address = base
    count = 0
    starts = {index: name for name, index in found.procs.items()}
    skip = False
    for index, item in enumerate(found.items):
        name = starts.get(index)
        if name in found.publics:
            segment, offset = machine.symbol(name)
            if segment * 16 + offset != address:
                return count, '%s: the listing has it at %05X, the map at %05X' % (name, address, segment * 16 + offset)
        if skip:
            skip = False
            continue
        if item[0] == 'data':
            address += item[1]
            continue
        code = bytes(machine.read(address >> 4, address & 15, 16))
        decoded = next(decoder.disasm(code, address, 1), None)
        if decoded is None:
            return count, '%s line %d: %s: not decoded' % (item[4], item[3], item[2])
        if code[:1] == b'\x90' and item[1] != 'nop' and index and found.items[index - 1][0] == 'insn' \
                and found.items[index - 1][1].startswith('j'):
            # TASM's one pass leaves a nop behind a forward jump that it
            # found to be short (files with inline assembly).
            address += 1
            code = bytes(machine.read(address >> 4, address & 15, 16))
            decoded = next(decoder.disasm(code, address, 1), None)
        got = ' '.join(same(part) for part in decoded.mnemonic.split())
        want = ' '.join(same(part) for part in item[1].split())
        if want == 'call' and 'far ptr' in item[2] and code[:1] in (b'\x90', b'\x0e'):
            if code[:3] == b'\x90\x0e\xe8':
                address += 5
            elif code[:2] == b'\x0e\xe8':
                # The compiler's own form; TASM's has a nop behind it.
                after = found.items[index + 1] if index + 1 < len(found.items) else None
                address += 5 if code[4:5] == b'\x90' and not (after and after[0] == 'insn' and after[1] == 'nop') else 4
            else:
                return count, '%s line %d: %s: program %s' % (item[4], item[3], item[2], code[:5].hex())
        elif got != want and want in INVERSE and got == INVERSE[want] and index + 1 < len(found.items) \
                and found.items[index + 1][0] == 'insn' and found.items[index + 1][1] == 'jmp':
            skip = True
            address += decoded.size
        elif got != want:
            return count, '%s line %d: listing "%s", program "%s %s"' % (
                item[4], item[3], item[2], decoded.mnemonic, decoded.op_str)
        else:
            address += decoded.size
        count += 1
    if address - base != size:
        return count, 'the listing ends after %d bytes, the module has %d' % (address - base, size)
    return count, None


def check(link=None, out=None, only=None, say=print):
    link, out = link or LINK, out or OUT
    from capstone import Cs, CS_ARCH_X86, CS_MODE_16
    loaded = machine()
    decoder = Cs(CS_ARCH_X86, CS_MODE_16)
    where = modules(loaded, link / 'DUNE2.MAP')
    failures = files = instructions = size = 0
    good = set()
    for row, (_options, name) in sorted(rows(link).items()):
        path = out / row / (name[:-2] + '.ASM')
        if only and name not in only:
            continue
        if not path.exists():
            say('%-8s %-12s no listing' % (row, name))
            failures += 1
            continue
        found = Listing(path)
        if not found.items:
            good.add(row)           # data only
            continue
        base, length = where[found.segment]
        count, message = check_listing(loaded, decoder, found, base, length)
        files += 1
        instructions += count
        if message:
            failures += 1
            say('%-8s %-12s DIFFERS after %d instructions: %s' % (row, name, count, message))
        else:
            size += length
            good.add(row)
    say('%d listings compared with the program: %d instructions; %d equal (%d bytes), %d failures'
        % (files, instructions, len(good), size, failures))
    return good


def statement(source, line):
    """The lines of the statement that begins at a line of a C file."""
    sys.path.insert(0, str(ROOT / 'tools'))
    import dune2_port_lower
    lines = source_path(source).read_bytes().decode('latin-1').replace('\r\n', '\n').split('\n')
    return dune2_port_lower.statement_lines(lines, line)


def entry(source, line, kind, order, evidence, config=None):
    """Puts one place into the table of orders of the configuration
    (order_sites), with the hash of the statement's lines as they are now."""
    import hashlib
    import json
    config = config or ROOT / ('src/native/dos/adaptations%s.json' % ('' if VERSION == 'v100' else '-' + VERSION))
    line = int(line)
    text = hashlib.sha256('\n'.join(statement(source, line)).encode('latin-1')).hexdigest()
    data = json.loads(Path(config).read_text())
    table = data.setdefault('order_sites', [])
    new = dict(file=source, line=line, kind=kind, sha256=text, order=order, evidence=evidence)
    table[:] = [old for old in table if (old['file'], old['line'], old['kind']) != (source, line, kind)] + [new]
    table.sort(key=lambda e: (e['file'], e['line']))
    Path(config).write_text(json.dumps(data, indent=1) + '\n')
    return 0


def masked(source, line):
    """The instructions of a statement with numbers and labels left out:
    what must be equal for two builds to evaluate it alike."""
    lines = statement(source, line)
    found = listing(source).lines(line, line + len(lines) - 1)
    return [re.sub(r'@\w+|\d+', '#', ' '.join(item[2].split())) for item in found]


def carry():
    """Makes the table order_sites of v1.07 from that of v1.0: an entry is
    taken over where v1.07's file has the same statement as often and its
    listing has the same instructions for it, numbers apart."""
    import json
    table = json.loads((ROOT / 'src/native/dos/adaptations.json').read_text()).get('order_sites') or []
    def occurrences(source, text):
        try:
            lines = source_path(source).read_bytes().decode('latin-1').replace('\r\n', '\n').split('\n')
        except StopIteration:
            return []
        return [n + 1 for n in range(len(lines)) if lines[n:n + len(text)] == text]

    before = []
    for old in table:
        text = statement(old['file'], old['line'])
        before.append((old, text, masked(old['file'], old['line']), occurrences(old['file'], text)))
    select('v107')
    taken = other = 0
    for old, text, instructions, first in before:
        places = occurrences(old['file'], text)
        if old['file'] in sources() and len(places) == len(first):
            # A statement that stands several times: the same one in order.
            places = [places[first.index(old['line'])]]
        if old['file'] not in sources() or len(places) != 1:
            print('%s %d %s: v1.07 has the statement %d times%s' % (
                old['file'], old['line'], old['kind'], len(places),
                '' if old['file'] in sources() else '; the file is not in its build'))
            other += 1
        elif masked(old['file'], places[0]) != instructions:
            print('%s %d %s: other instructions in v1.07 (line %d)' % (old['file'], old['line'], old['kind'], places[0]))
            other += 1
        else:
            note = old['evidence'] + '; v1.07: the same instructions as v1.0 at line %d' % old['line']
            entry(old['file'], places[0], old['kind'], old['order'], note)
            taken += 1
    print('%d entries taken over, %d not' % (taken, other))
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--version', default='v100', choices=('v100', 'v107'))
    parser.add_argument('--build', action='store_true')
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--carry', action='store_true')
    parser.add_argument('--entry', nargs=5, metavar=('FILE', 'LINE', 'KIND', 'ORDER', 'EVIDENCE'))
    parser.add_argument('rest', nargs='*')
    args = parser.parse_args()
    select(args.version)
    if args.build:
        return 0 if build() else 1
    if args.check:
        return 0 if len(check()) == len(rows()) else 1
    if args.carry:
        return carry()
    if args.entry:
        return entry(*args.entry)
    if args.rest:
        found = listing(args.rest[0])
        first = int(args.rest[1])
        last = int(args.rest[2]) if len(args.rest) > 2 else first + len(statement(args.rest[0], first)) - 1
        for item in found.lines(first, last):
            print('%5d %-28s %s' % (item[3], item[4], item[2]))
    return 0


if __name__ == '__main__':
    sys.exit(main())
