#!/usr/bin/env python3
r"""Build DUNE2.EXE from src/ and compare its checksum with the original's.

  python3 tools/build_dune2.py v1.0       src/dune2
  python3 tools/build_dune2.py v1.07      src/dune2-v107, then src/dune2 for
                                          every file that did not change

The result is build/dune2-VERSION/DUNE2.EXE, with the linker's DUNE2.MAP.
Only the sources, the link plan and the Borland tools are read; no original
game file is needed. docs/building.md explains what the build has to
reproduce besides the code.

The link plan, link/dune2-link.json in the source folder, holds
  tlink        options, start-up object, output names, library list
  library      name of the library made here and its TLIB option
  link_date    DOS date during the link; TLINK stores it in the program
  source_time  file time of every source copy; it reaches TASM through bcc
               and can change the order of public names
  modules      in link order, each with
    object     object name
    place      overlay, resident or library (a member of WW.LIB)
    tool       bcc, tasm or generated (an empty code segment)
    source     path of the source file under src/dune2
    files      every file the compiler needs, with its DOS name
    options    options of the compiler or assembler
"""
import json
import os
import posixpath
import re
import struct
import time
from concurrent.futures import ThreadPoolExecutor

import borland

SOURCES = {'v1.0': ('src/dune2',), 'v1.07': ('src/dune2-v107', 'src/dune2')}
DEFAULT_JOBS = max(1, min(16, (os.cpu_count() or 4) - 4))
# CLRMEM.COM, assembled from tools/clrmem.asm: clears the free memory in
# front of every compilation. Without it the code that bcc makes can depend
# on the file compiled before it, and so on the number of jobs.
CLEAR_MEMORY = bytes.fromhex(
    'bcf406bb7000b44acd21fcbbffffb448cd2109db741db448cd2172178ec089da31ff31c0b90800f3ab8cc0408ec04a75'
    'efebd8b80043cd2f3c807566b81043cd2f891eeb018c06ed01b408ff1eeb0109c0744fa3ef0189c2b409ff1eeb0109c0'
    '74458916f1018916e5010e07bff40131c0b90002f3ab8c0ee301bedb01b40bff1eeb0109c074208106e70100048316e9'
    '0100ff0eef0175e28b16f101b40aff1eeb01b8004ccd210e1fbab501b409cd21b8014ccd21434c524d454d3a20657874'
    '656e646564206d656d6f7279206e6f7420636c65617265640d0a24000400000000f40100000000000000000000000000'
    '00000090')


def find(folders, name):
    """The first of the source folders that has the file."""
    for folder in folders:
        if (folder / name).is_file():
            return folder / name
    raise SystemExit('no source file %s in %s' % (name, ', '.join(str(f) for f in folders)))


def define(plan, folders, name):
    """Add -DNAME to the C modules whose source tests NAME."""
    if not re.fullmatch(r'[A-Z][A-Z0-9_]*', name):
        raise SystemExit('--define takes a name in capitals: ' + name)
    test = re.compile(r'^[ \t]*#[ \t]*ifn?def[ \t]+%s\b' % name, re.M)
    hits = [m for m in plan['modules'] if m['tool'] == 'bcc' and
            test.search(find(folders, m['source']).read_text('latin-1'))]
    if not hits:
        raise SystemExit('--define %s: no C file tests this name' % name)
    for module in hits:
        module['options'] += ' -D' + name
    print('%s defined for %s' % (name, ', '.join(m['source'] for m in hits)))


def stage(module, folders, work, stamp):
    """Put the files of a module under their DOS names in one folder. Returns their size."""
    folder = work / module['object']
    folder.mkdir()
    if module['tool'] == 'generated':
        (folder / (module['object'] + '.ASM')).write_text(
            "%s segment %s public '%s'\r\n%s ends\r\nend\r\n" % (
                module['segment'], module['align'], module['class'], module['segment']), newline='')
        return 1
    size = 0
    for name, short in module['files'].items():
        data = find(folders, name).read_bytes()
        # The sources include each other by their readable names. Program
        # files name a file beside them without its folder.
        for other, other_short in module['files'].items():
            data = data.replace(b'"%s"' % other.encode(), b'"%s"' % other_short.encode())
            if not other.startswith('include/'):
                data = data.replace(b'"%s"' % posixpath.basename(other).encode(), b'"%s"' % other_short.encode())
        (folder / short).write_bytes(data)
        os.utime(folder / short, (stamp, stamp))
        size += len(data)
    return size


def command(module):
    name = module['object']
    if module['tool'] == 'bcc':
        return r'bcc %s -c -IC:\BC\INCLUDE -o%s.OBJ %s > %s.TXT' % (
            module['options'], name, module['files'][module['source']], name)
    source = name + '.ASM' if module['tool'] == 'generated' else module['files'][module['source']]
    return 'tasm /ml /m2 %s %s,%s.OBJ > %s.TXT' % (module.get('options', ''), source, name, name)


def compile_all(plan, folders, work, args):
    # Local time, as DOSBox shows the host's file times to DOS.
    stamp = time.mktime(tuple(plan['source_time']) + (0, 0, -1))
    jobs = []
    for m in plan['modules']:
        size = stage(m, folders, work, stamp)
        jobs.append((size, ['cd ' + m['object'], command(m), 'copy %s.OBJ .. > NUL' % m['object'], 'cd ..']))
    # Several DOSBox runs share the work by the size of what each has to read.
    runs = [[0, []] for _ in range(max(1, min(args.jobs, len(jobs))))]
    for size, lines in sorted(jobs, key=lambda job: -job[0]):
        number = min(range(len(runs)), key=lambda n: runs[n][0])
        runs[number][0] += size
        runs[number][1] += ['CLRMEM >> CLRMEM%d.TXT' % number] + lines
    (work / 'CLRMEM.COM').write_bytes(CLEAR_MEMORY)
    with ThreadPoolExecutor(len(runs)) as pool:
        list(pool.map(lambda n: borland.run_dos(work, args.toolchain, args.dosbox, 'C%d.BAT' % n, runs[n][1], 'max'),
                      range(len(runs))))
    for number in range(len(runs)):
        said = work / ('CLRMEM%d.TXT' % number)
        if not said.is_file():
            raise SystemExit('DOSBox did not run, see %s' % (work / ('C%d.LOG' % number)))
        if said.read_text(errors='replace').strip():
            raise SystemExit('The memory was not cleared between compilations, see %s' % said)
    missing = [m for m in plan['modules'] if not (work / (m['object'] + '.OBJ')).is_file()]
    if missing:
        raise SystemExit('Not compiled:\n' + '\n'.join('  %s, messages in %s/%s.TXT' % (
            m.get('source', 'empty segment'), m['object'], m['object']) for m in missing))


def link(plan, work, args):
    tlink = plan['tlink']
    places = {place: [m['object'] for m in plan['modules'] if m['place'] == place]
              for place in ('overlay', 'resident', 'library')}
    lines, row = [], tlink['options']
    for word in [tlink['startup'], '/o'] + places['overlay'] + ['/o-'] + places['resident']:
        if len(row) + len(word) > 70:
            lines.append(row + ' +')
            row = word
        else:
            row += ' ' + word
    lines += [row, tlink['exe'], tlink['map'], '+'.join(tlink['libraries'])]
    (work / 'DUNE2.RSP').write_text('\r\n'.join(lines) + '\r\n', newline='')
    library = plan['library']
    (work / 'WW.RSP').write_text(' &\r\n'.join('+' + n for n in places['library']) + '\r\n', newline='')
    # SETDATE.COM: mov cx,year / mov dx,month and day / mov ah,2Bh / int 21h / ret
    year, month, day = plan['link_date']
    (work / 'SETDATE.COM').write_bytes(struct.pack('<BHBBB', 0xb9, year, 0xba, day, month) + b'\xb4\x2b\xcd\x21\xc3')
    borland.run_dos(work, args.toolchain, args.dosbox, 'LINK.BAT', [
        'SETDATE', 'tlib %s %s @WW.RSP > TLIB.TXT' % (library['name'], library['tlib']),
        'tlink @DUNE2.RSP > LINK.TXT'], 'max')
    said = work / 'LINK.TXT'
    text = said.read_text(errors='replace') if said.is_file() else 'TLINK did not run'
    messages = [line for line in text.splitlines() if line.strip() and not line.startswith('Turbo Link')]
    if messages or not (work / tlink['exe']).is_file():
        raise SystemExit('The link failed:\n' + '\n'.join(messages))


def main():
    parser = borland.arguments(__doc__)
    parser.add_argument('version', choices=SOURCES)
    parser.add_argument('--define', action='append', default=[], metavar='NAME',
                        help='build a variant: define NAME for the C files that test it, for example '
                             'NO_MANUAL_QUESTIONS. The result is not the original and is not checked')
    parser.add_argument('--jobs', type=int, default=DEFAULT_JOBS, help='DOSBox runs at once (default %(default)s)')
    args = parser.parse_args()
    args.toolchain = borland.check_toolchain(args.toolchain)
    folders = [borland.ROOT / name for name in SOURCES[args.version]]
    plan = json.loads((folders[0] / 'link/dune2-link.json').read_text())
    for name in args.define:
        define(plan, folders, name)
    target = 'dune2-' + args.version + ''.join('-' + n.lower().replace('_', '-') for n in args.define)
    expected = None if args.define else borland.sums(borland.CHECKSUMS)['dune2-%s/DUNE2.EXE' % args.version]
    with borland.Work(args.work) as work:
        started = time.time()
        compile_all(plan, folders, work, args)
        link(plan, work, args)
        print('%d modules compiled and linked in %d s' % (len(plan['modules']), time.time() - started))
        borland.deliver(work, [plan['tlink']['exe'], plan['tlink']['map']], target, expected)


if __name__ == '__main__':
    main()
