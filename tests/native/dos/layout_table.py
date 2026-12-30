#!/usr/bin/env python3
"""The layout of every struct and union of src/dune2 in DOS and on the host.

  python3 tests/native/dos/layout_table.py            write layout_table.txt
  python3 tests/native/dos/layout_table.py --borland DIR
      also compile a program with Borland C++ 3.1 (DOSBox, DOS_TOOLCHAIN)
      that prints sizeof and offsetof of the records, and compare

DOS: packed, char 1, int/short/enum 2, long 4, pointer 4 (no record has a
near pointer: checked). Host (PORT.txt): the same integers, pointer 8,
packed. Records of the headers and of the .c files, nested and local ones
included. Needs pycparser and gcc (the preprocessor).
"""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

from pycparser import c_ast, c_parser

ROOT = Path(__file__).resolve().parents[3]
SRC = ROOT / 'src/dune2'
INC = SRC / 'include'
OUT = Path(__file__).with_name('layout_table.txt')

HEADERS = ['dune2.h'] + sorted(p.name for p in INC.glob('[ge]_*.h'))


def blank(text):
    """Comments and literals replaced by spaces, lines kept."""
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'',
                  lambda m: re.sub(r'[^\n]', ' ', m.group()), text, flags=re.S)


def preprocess(text):
    done = subprocess.run(['gcc', '-E', '-P', '-nostdinc', '-I', str(INC), '-Dfar=', '-Dhuge=',
                           '-Dinterrupt=', '-Dcdecl=', '-Dpascal=', '-'], input=text,
                          capture_output=True, text=True, check=True)
    return done.stdout


def brace_end(text, start):
    depth = 0
    for i in range(start, len(text)):
        depth += {'{': 1, '}': -1}.get(text[i], 0)
        if depth == 0 and text[i] == '}':
            return i
    raise ValueError('unbalanced braces')


def local_records(path):
    """(line, declaration text, name, is typedef) of the record definitions
    that are not inside another one."""
    text = blank(path.read_text(encoding='latin-1'))
    last = -1
    for m in re.finditer(r'\b(typedef\s+)?(struct|union)\b\s*(\w+)?\s*\{', text):
        if m.start() < last:
            continue
        end = brace_end(text, m.end() - 1)
        last = end
        after = re.match(r'\s*(?:far\s*)?\*?\s*(\w+)?', text[end + 1:]).group(1)
        tag = m.group(3)
        line = text.count('\n', 0, m.start()) + 1
        body = text[m.start(2):end + 1]
        name = (after if m.group(1) else tag) or after or 'anonymous'
        yield line, body, name, bool(m.group(1)) and after, tag


class Ptr:
    pass


class Layout:
    def __init__(self):
        self.typedefs = {}
        self.tags = {}

    # sizes: (dos, host, holds a pointer)
    def size(self, node):
        if isinstance(node, c_ast.TypeDecl):
            return self.size(node.type)
        if isinstance(node, (c_ast.PtrDecl, c_ast.FuncDecl)):
            return 4, 8, True
        if isinstance(node, c_ast.ArrayDecl):
            d, h, p = self.size(node.type)
            n = self.value(node.dim)
            return d * n, h * n, p
        if isinstance(node, c_ast.Enum):
            return 2, 2, False
        if isinstance(node, c_ast.IdentifierType):
            names = node.names
            if len(names) == 1 and names[0] in self.typedefs:
                return self.size(self.typedefs[names[0]])
            if 'char' in names:
                return 1, 1, False
            if 'long' in names:
                return 4, 4, False
            if set(names) <= {'int', 'short', 'signed', 'unsigned'}:
                return 2, 2, False
            raise ValueError('type %s' % names)
        if isinstance(node, (c_ast.Struct, c_ast.Union)):
            r = self.record(node)
            return r['dos'], r['host'], r['pointer']
        raise ValueError(type(node).__name__)

    def value(self, e):
        if isinstance(e, c_ast.Constant):
            return int(e.value.rstrip('uUlL'), 0)
        if isinstance(e, c_ast.BinaryOp):
            return eval('%d %s %d' % (self.value(e.left), e.op.replace('/', '//'), self.value(e.right)))
        raise ValueError('array dimension %r' % e)

    def record(self, node):
        if node.decls is None:
            node = self.tags[(type(node).__name__, node.name)]
        union = isinstance(node, c_ast.Union)
        dos = host = bits = 0
        sizes_d, sizes_h, fields, pointer = [0], [0], [], False
        for decl in node.decls:
            if decl.bitsize is not None:
                # Borland: from the low bit on, no padding when they fill
                # words exactly. Only that case occurs (Tile 9 + 7).
                assert not union
                width = self.value(decl.bitsize)
                fields.append((decl.name, dos, host, '%d bits from bit %d' % (width, bits), False))
                bits += width
                if bits >= 16:
                    assert bits == 16, 'bit-fields across a word: not established'
                    dos, host, bits = dos + 2, host + 2, 0
                continue
            assert bits == 0, 'bit-fields that do not fill a word: not established'
            d, h, p = self.size(decl.type)
            fields.append((decl.name or '(unnamed)', dos, host, spell(decl.type), p))
            pointer |= p
            if union:
                sizes_d.append(d)
                sizes_h.append(h)
            else:
                dos, host = dos + d, host + h
        assert bits == 0
        if union:
            dos, host = max(sizes_d), max(sizes_h)
        return {'dos': dos, 'host': host, 'pointer': pointer, 'fields': fields, 'union': union,
                'node': node}


def spell(node):
    if isinstance(node, c_ast.TypeDecl):
        return spell(node.type)
    if isinstance(node, c_ast.PtrDecl):
        return 'code pointer' if isinstance(node.type, c_ast.FuncDecl) else spell(node.type) + ' *'
    if isinstance(node, c_ast.ArrayDecl):
        dim = node.dim
        return spell(node.type) + ('[%s]' % (dim.value if isinstance(dim, c_ast.Constant) else 'n'))
    if isinstance(node, c_ast.IdentifierType):
        return ' '.join(node.names)
    if isinstance(node, c_ast.FuncDecl):
        return 'code pointer'
    kind = type(node).__name__.lower()
    return '%s %s' % (kind, node.name or '{...}')


def nested(node, prefix):
    """Records defined inside a record, with a dotted name."""
    for decl in node.decls or ():
        t = decl.type
        while isinstance(t, (c_ast.TypeDecl, c_ast.ArrayDecl, c_ast.PtrDecl)):
            t = t.type
        if isinstance(t, (c_ast.Struct, c_ast.Union)) and t.decls:
            yield prefix + '.' + (decl.name or '?'), t
            yield from nested(t, prefix + '.' + (decl.name or '?'))


def header_line(name):
    for header in sorted(INC.glob('*.h')):
        text = blank(header.read_text(encoding='latin-1'))
        for m in re.finditer(r'\b(typedef\s+)?(struct|union)\b\s*(\w+)?\s*\{', text):
            end = brace_end(text, m.end() - 1)
            after = re.match(r'\s*(\w+)?', text[end + 1:]).group(1)
            if name in (m.group(3), after):
                return 'include/%s:%d' % (header.name, text.count('\n', 0, m.start()) + 1)
        m = re.search(r'typedef struct %s \{[^}]*\} %s;' % (name, name), text)
        if m:
            return 'include/%s:%d' % (header.name, text.count('\n', 0, m.start()) + 1)
    return 'include'


def collect():
    """[(name, where, record)], headers first."""
    for path in [*INC.glob('*.h'), *SRC.rglob('*.c')]:
        assert not re.search(r'\bnear\b\s*\*', blank(path.read_text(encoding='latin-1'))), path
    head = preprocess(''.join('#include "%s"\n' % h for h in HEADERS))
    ast = c_parser.CParser().parse(head)
    layout = Layout()
    records = []
    for ext in ast.ext:
        if isinstance(ext, c_ast.Typedef):
            layout.typedefs[ext.name] = ext.type
            t = ext.type.type if isinstance(ext.type, c_ast.TypeDecl) else None
            if isinstance(t, (c_ast.Struct, c_ast.Union)) and t.decls:
                if t.name:
                    layout.tags[(type(t).__name__, t.name)] = t
                records.append((ext.name, header_line(ext.name), t))
        elif isinstance(ext, c_ast.Decl) and isinstance(ext.type, (c_ast.Struct, c_ast.Union)) \
                and ext.type.decls:
            layout.tags[(type(ext.type).__name__, ext.type.name)] = ext.type
            records.append((ext.type.name, header_line(ext.type.name), ext.type))
    result = [(n, w, layout.record(t), None) for n, w, t in records]
    for name, where, t in records:
        result += [(n, where, layout.record(sub), None) for n, sub in nested(t, name)]

    names = {r[0] for r in result}
    for path in sorted(SRC.rglob('*.c')):
        raw = path.read_text(encoding='latin-1')
        found = list(local_records(path))
        if not found:
            continue
        stripped = blank(raw)
        macros = [(stripped.count('\n', 0, m.start()) + 1, m.group() + '\n') for m in re.finditer(
            r'^#define(?:[^\n\\]|\\\n|\\.)*', stripped, re.M)]
        aliases = [(stripped.count('\n', 0, m.start()) + 1, m.group()) for m in re.finditer(
            r'^typedef\s[^{};]*;', stripped, re.M)]
        before = []                 # earlier records of the file
        for line, body, name, typedef_name, tag in found:
            # only the macros in front of the record: later ones rename members
            defines = ''.join(text for at, text in macros if at < line)
            # aliases and earlier records, in the order of the file
            earlier = [text for at, text in sorted(
                [a for a in aliases if a[0] < line] + before)]
            decl = ('typedef %s %s;' % (body, typedef_name) if typedef_name else
                    ('%s;' % body if tag else 'struct wrap_%d { %s x; };' % (line, body)))
            unit = head + preprocess('#include "dune2.h"\n' + defines).strip() + '\n'
            own = preprocess(defines + '\n'.join(earlier)
                             + '\nstruct marker_ { int marker_; };\n' + decl + '\n')
            # tags of plain typedefs (Scroll) come before their records
            tree = c_parser.CParser().parse(unit + own)
            local = Layout()
            local.typedefs, local.tags = dict(layout.typedefs), dict(layout.tags)
            seen_marker, wanted = False, None
            for ext in tree.ext:
                t = None
                if isinstance(ext, c_ast.Typedef):
                    local.typedefs[ext.name] = ext.type
                    t = getattr(ext.type, 'type', None)
                elif isinstance(ext, c_ast.Decl):
                    t = ext.type
                if isinstance(t, (c_ast.Struct, c_ast.Union)) and t.decls:
                    if t.name:
                        local.tags[(type(t).__name__, t.name)] = t
                    if t.name == 'marker_':
                        seen_marker = True
                    elif seen_marker:
                        wanted = t
            assert wanted is not None, (path, line)
            if wanted.name and wanted.name.startswith('wrap_'):
                wanted = wanted.decls[0].type.type
            where = '%s:%d' % (path.relative_to(SRC), line)
            label = name if name not in names else '%s(%s)' % (name, path.stem)
            names.add(label)
            result.append((label, where, local.record(wanted), (decl, earlier, defines)))
            result += [(n, where, local.record(sub), None) for n, sub in nested(wanted, label)]
            before.append((line, decl))
    return result


def report(result):
    lines = ['Layout of the records of src/dune2: made by layout_table.py, do not edit.',
             'ptr: the record holds a pointer, itself or in a nested record.', '',
             '%-34s %5s %5s %-4s %s' % ('record', 'DOS', 'host', 'ptr', 'defined at')]
    for name, where, r, _ in result:
        lines.append('%-34s %5d %5d %-4s %s' % (
            ('union ' if r['union'] else '') + name, r['dos'], r['host'],
            'yes' if r['pointer'] else '-', where))
    lines.append('')
    lines.append('%d records, %d with a pointer.' % (
        len(result), sum(r['pointer'] for _n, _w, r, _ in result)))
    for name, where, r, _ in result:
        lines += ['', '%s%s  %s  DOS %d, host %d' % (
            'union ' if r['union'] else '', name, where, r['dos'], r['host'])]
        for field, dos, host, kind, pointer in r['fields']:
            lines.append('  +%02X %4d  host %4d  %-22s %s%s' % (
                dos, dos, host, field, kind, '   <- moved' if dos != host else ''))
    return '\n'.join(lines) + '\n'


def borland(result, out):
    """sizeof and offsetof as Borland C++ 3.1 computes them."""
    out = Path(out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    for header in INC.glob('*.h'):
        shutil.copyfile(header, out / header.name.upper())
    program = ['#include <stdio.h>', '#include <stddef.h>']
    program += ['#include "dune2.h"']
    body, want = [], {}
    for i, (name, _where, r, local) in enumerate(result):
        if '.' in name:
            continue
        if local is None:
            tag = name
            kind = name
        else:
            decl, earlier, defines = local
            # a translation unit of its own, so that local names and macros
            # of different files cannot meet
            kind = 'R%d' % i
            last = preprocess(defines + decl).strip().rstrip(';')
            if last.startswith('typedef'):
                tag = last.split()[-1]
            elif last.startswith('struct wrap_'):
                tag = 'struct ' + last.split()[1]
            else:
                tag = ' '.join(last.split()[:2])
            source = ['#include <stdio.h>', '#include <stddef.h>', '#include "dune2.h"',
                      defines] + earlier + [decl]
            body.append((kind, tag, r, source, last.startswith('struct wrap_')))
            continue
        body.append((kind, tag, r, None, False))
    units = []
    head = list(program)
    head.append('int main(void)\n{')
    for kind, tag, r, source, wrapped in body:
        fields = [f for f in r['fields'] if 'bits' not in f[3] and f[0] != '(unnamed)']
        lines = ['    printf("%s %%u\\n", (unsigned)sizeof(%s));' % (
            kind, tag)]
        for field, dos, _host, _kind, _p in fields:
            if wrapped:
                field_expr = 'x.' + field
                lines.append('    printf("%s.%s %%u\\n", (unsigned)offsetof(%s, %s));' % (
                    kind, field, tag, field_expr))
            else:
                lines.append('    printf("%s.%s %%u\\n", (unsigned)offsetof(%s, %s));' % (
                    kind, field, tag, field))
        if wrapped:
            lines[0] = '    printf("%s %%u\\n", (unsigned)sizeof(%s));' % (kind, tag)
        want['%s' % kind] = r['dos']
        for field, dos, *_ in fields:
            want['%s.%s' % (kind, field)] = dos
        if source is None:
            head += lines
        else:
            units.append((kind, '\n'.join(source + ['int main(void)\n{'] + lines + ['    return 0;\n}', ''])))
    units.insert(0, ('HDRS', '\n'.join(head + ['    return 0;\n}', ''])))
    sources = []
    for stem, text in units:
        path = out / (stem.upper() + '.C')
        path.write_text(text, encoding='latin-1', newline='\r\n')
        sources.append(path.stem)
    batch = ['@echo off', r'path C:\BC\BIN', 'D:']
    for stem in sources:
        batch += [r'bcc -ml -IC:\BC\INCLUDE -LC:\BC\LIB %s.C > %s.TXT' % (stem, stem),
                  'if exist %s.EXE %s.EXE > %s.OUT' % (stem, stem, stem)]
    (out / 'RUN.BAT').write_text('\r\n'.join(batch + ['exit', '']), newline='')
    (out / 'dosbox.conf').write_text(
        '[sdl]\noutput=surface\n[dosbox]\nmemsize=16\n[cpu]\ncore=normal\ncycles=fixed 200000\n'
        '[mixer]\nnosound=true\n')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               LD_LIBRARY_PATH=os.environ.get('DOSBOX_LIBRARY_PATH', '/usr/lib/x86_64-linux-gnu'))
    toolchain = Path(os.environ['DOS_TOOLCHAIN']).resolve()
    subprocess.run([os.environ.get('DOSBOX', '/usr/bin/dosbox'), '-conf', str(out / 'dosbox.conf'),
                    '-c', 'mount c "%s"' % toolchain, '-c', 'mount d "%s"' % out, '-c', 'D:',
                    '-c', 'RUN.BAT', '-c', 'exit'], env=env, capture_output=True, timeout=600)
    got, failed = {}, []
    for stem in sources:
        path = out / (stem + '.OUT')
        if not path.exists():
            failed.append(stem)
            continue
        for line in path.read_text().split('\n'):
            if line.strip():
                key, value = line.split()
                got[key] = int(value)
    wrong = {k: (v, got.get(k)) for k, v in want.items() if got.get(k) != v}
    print('Borland: %d programs, %d sizes and offsets compared, %d differ, not compiled: %s' % (
        len(sources), len(want), len(wrong), failed or 'none'))
    for k, v in list(wrong.items())[:30]:
        print('  %s: table %s, Borland %s' % (k, *v))
    return not wrong and not failed


def main():
    result = collect()
    OUT.write_text(report(result))
    print('%s: %d records, %d with a pointer' % (
        OUT.name, len(result), sum(r['pointer'] for _n, _w, r, _ in result)))
    if '--borland' in sys.argv:
        return 0 if borland(result, sys.argv[sys.argv.index('--borland') + 1]) else 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
