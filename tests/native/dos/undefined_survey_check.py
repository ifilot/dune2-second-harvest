#!/usr/bin/env python3
"""The surveys behind the adaptations "undefined behaviour", run again:

  casts     every translated C file compiled by a host gcc with Borland's
            headers (inline assembler removed): casts between function types,
            unprototyped or undeclared functions, unset locals, array bounds
  link      the same objects linked with -flto: declarations of one name that
            differ between files
  asm       argument words that an assembler procedure reads against the
            parameters of its C declaration

The findings must be the ones listed here; a new one fails the run."""
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SOURCE = ROOT / 'src/dune2'
WORK = ROOT / 'build/dune2/undefined-survey'
CC = os.environ.get('SURVEY_CC', 'x86_64-w64-mingw32-gcc')     # long of 32 bits, as in DOS
LINK_CC = os.environ.get('SURVEY_LINK_CC', 'gcc')             # long of 64 bits: int and long differ

# (file, warning, how many); what each one is stands in the notes.
EXPECTED = {
    ('engine/files/file.c', 'array-bounds=', 1),
    ('engine/files/resfile.c', 'maybe-uninitialized', 1),
    ('game/gameinit.c', 'aggressive-loop-optimizations', 2),
    ('game/mapview.c', 'maybe-uninitialized', 2),
    ('game/mapview.c', 'uninitialized', 1),
    ('game/math.c', 'uninitialized', 2),
    ('sound/sounddrv.c', 'maybe-uninitialized', 2),
    ('ui/score.c', 'incompatible-pointer-types', 2),
    ('ui/score.c', 'maybe-uninitialized', 3),
    ('ui/widget.c', 'cast-function-type', 1),
}
KINDS = ('cast-function-type', 'incompatible-pointer-types', 'strict-prototypes',
         'implicit-function-declaration', 'uninitialized', 'maybe-uninitialized',
         'array-bounds=', 'aggressive-loop-optimizations', 'lto-type-mismatch')


def strip(text):
    """Comments and inline assembler away; lines keep their numbers."""
    keep = lambda m: '\n' * m.group(0).count('\n')
    token = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
    text = token.sub(lambda m: ' ' + keep(m) if m.group(0)[0] == '/' else m.group(0), text)
    text = re.sub(r'\basm\s*\{[^}]*\}', lambda m: ';' + keep(m), text)
    text = re.sub(r'\basm\b[^\n]*', ';', text)
    text = re.sub(r'\b(_seg|_es|_ds|_ss|huge)\b', '', text)
    # gcc keeps `signed char` and `char` apart; Borland built without -K
    return re.sub(r'\bsigned char\b', 'char', text)


def prepare():
    shutil.rmtree(WORK, ignore_errors=True)
    for path in SOURCE.rglob('*.[ch]'):
        out = WORK / 'src' / path.relative_to(SOURCE)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(strip(path.read_text(encoding='latin1')), encoding='latin1')
    borland = Path(os.environ['DOS_TOOLCHAIN']) / 'BC/INCLUDE'
    for path in borland.rglob('*'):
        if path.suffix.lower() != '.h':
            continue
        out = WORK / 'bc' / str(path.relative_to(borland)).lower()
        out.parent.mkdir(parents=True, exist_ok=True)
        text = path.read_bytes().replace(b'\r', b'').replace(b'\x1a', b'').decode('latin1')
        text = re.sub(r'.*define MK_FP.*', 'void *MK_FP(unsigned seg, unsigned ofs);', text)
        out.write_text(text, encoding='latin1')
    registers = ['extern unsigned short _%s;' % r for r in 'AX BX CX DX SI DI ES DS SS CS SP BP FLAGS'.split()]
    registers += ['extern unsigned char _%s;' % r for r in 'AL AH BL BH CL CH DL DH'.split()]
    (WORK / 'registers.h').write_text('\n'.join(registers) + '\n')


def compile_all():
    plan = json.loads((SOURCE / 'link/dune2-link.json').read_text())
    sources = [m['source'] for m in plan['modules'] if m['tool'] == 'bcc']
    macros = ['far', 'near', 'huge', 'interrupt', '_Cdecl', '__cdecl', 'cdecl', 'pascal',
              '_far', '__far', '_FAR', '_seg', '_es', '_ds', '_ss', '_cs']
    flags = ['-std=gnu89', '-nostdinc', '-isystem', str(WORK / 'bc'), '-I', 'include',
             '-include', str(WORK / 'registers.h'), '-D__LARGE__', '-D__attribute=attr_', '-U__STDC__',
             '-D__BORLANDC__=0x410', '-D__TURBOC__=0x410', '-D__MSDOS__', '-fsigned-char', '-fno-builtin',
             '-O2', '-Wall', '-Wextra', '-Wstrict-prototypes', '-Wincompatible-pointer-types',
             '-Wuninitialized', '-Wmaybe-uninitialized'] + ['-D%s=' % m for m in macros]
    found, errors, objects = {}, [], []
    for name in sources:
        out = WORK / (name.replace('/', '_') + '.o')
        run = subprocess.run([CC, *flags, '-c', name, '-o', str(out)], cwd=WORK / 'src',
                             stderr=subprocess.PIPE, text=True, errors='replace')
        errors += [line for line in run.stderr.splitlines() if ' error: ' in line]
        lto = str(out) + '.lto.o'
        subprocess.run([LINK_CC, *flags, '-flto', '-w', '-c', name, '-o', lto], cwd=WORK / 'src')
        objects.append(lto)
        for line in run.stderr.splitlines():
            m = re.match(r'(?:\./)?([\w/]+\.[ch]):(\d+):\d+: warning: .*\[-W([\w=-]+?)\d?\]$', line)
            if m and m.group(3) in KINDS:
                found.setdefault((m.group(1), m.group(3)), set()).add(int(m.group(2)))
    link = subprocess.run([LINK_CC, '-flto', '-r', '-nostdlib', '-Wlto-type-mismatch', '-Wodr', *objects,
                           '-o', str(WORK / 'all.o')], stderr=subprocess.PIPE, text=True)
    mismatches = link.stderr.count('[-Wlto-type-mismatch]') + link.returncode
    # the linker's check must see a difference when there is one
    (WORK / 'one.c').write_text('void f(int, int, int);\nvoid g(void) { f(1, 2, 3); }\n')
    (WORK / 'two.c').write_text('void f(int a, int b, int c, int d) { (void)a; (void)b; (void)c; (void)d; }\n')
    for name in ('one', 'two'):
        subprocess.run([LINK_CC, '-O2', '-flto', '-c', name + '.c'], cwd=WORK, check=True)
    probe = subprocess.run([LINK_CC, '-flto', '-r', '-nostdlib', '-Wlto-type-mismatch', 'one.o', 'two.o', '-o', 'probe.o'],
                           cwd=WORK, stderr=subprocess.PIPE, text=True)
    if '[-Wlto-type-mismatch]' not in probe.stderr:
        errors.append('the link check does not see a planted difference: error: ')
    return len(sources), errors, found, mismatches


def asm_arguments():
    text = ''.join(re.sub(r'/\*.*?\*/', ' ', p.read_text('latin1'), flags=re.S)
                   for p in list(SOURCE.rglob('*.h')) + list(SOURCE.rglob('*.c')))
    params_re = r'\(((?:[^()]|\((?:[^()]|\([^()]*\))*\))*)\)\s*;'

    def words(name):
        m = (re.search(r'\(\s*far\s*\*\s*(?:far\s+)?' + name + r'\s*\)\s*' + params_re, text)
             or re.search(r'^[A-Za-z][^\n;{=()]*[\s*]' + name + r'\s*' + params_re, text, re.M))
        if not m:
            return None
        parts, depth, current = [], 0, ''
        for ch in m.group(1) + ',':
            depth += (ch == '(') - (ch == ')')
            if ch == ',' and depth == 0:
                parts.append(current.strip())
                current = ''
            else:
                current += ch
        total = 0
        for p in parts:
            if p in ('', 'void'):
                continue
            if '*' in p or '[' in p:
                total += 1 if re.search(r'\bnear\b', p) else 2
            else:
                total += 2 if re.search(r'\b(long|Dword|Text|Bytes|ScriptImage|Table)\b', p) else 1
        return total

    seen, more = 0, []
    for path in sorted(SOURCE.rglob('*.asm')):
        source = [line.split(';')[0] for line in path.read_text('latin1').splitlines()]
        equ = {}
        for line in source:
            m = re.match(r'\s*(\w+)\s+equ\s+([0-9][0-9a-fA-F]*?)(h?)\s*$', line)
            if m:
                equ[m.group(1)] = int(m.group(2), 16 if m.group(3) else 10)
        name, used = None, set()
        for line in source:
            m = re.match(r'\s*(\w+)\s+proc\b', line)
            if m:
                name, used = m.group(1).lstrip('_'), set()
            elif name and re.match(r'\s*\w+\s+endp\b', line):
                declared = words(name)
                if declared is None and name.startswith('graphics_'):
                    declared = words(name[9:])
                if declared is not None and used:
                    seen += 1
                    if (max(used) - 6) // 2 + 1 > declared:
                        more.append(name)
                name = None
            elif name:
                for m in re.finditer(r'\[\s*bp\s*\+\s*(\w+)\s*\]', line):
                    part = m.group(1)
                    value = equ.get(part)
                    if value is None and re.fullmatch(r'[0-9][0-9a-fA-F]*h', part):
                        value = int(part[:-1], 16)
                    elif value is None and part.isdigit():
                        value = int(part)
                    if value is not None and value >= 6:
                        used.add(value)
    return seen, more


def main():
    prepare()
    count, errors, found, mismatches = compile_all()
    got = {(f, kind, len(at)) for (f, kind), at in found.items()}
    print('%d files compiled by %s (link: %s), %d errors' % (count, CC, LINK_CC, len(errors)))
    for line in errors[:10]:
        print('  ' + line)
    for f, kind, n in sorted(got):
        print('  %-24s %-32s lines %s' % (f, kind, ' '.join(map(str, sorted(found[f, kind])))))
    ok = not errors and got == EXPECTED
    print('findings as listed' if got == EXPECTED else 'FINDINGS DIFFER: new %s, gone %s'
          % (sorted(got - EXPECTED), sorted(EXPECTED - got)))
    print('declarations that differ between files: %d' % mismatches)
    seen, more = asm_arguments()
    print('assembler procedures with arguments and a C declaration: %d; read more than declared: %s'
          % (seen, ', '.join(more) or 'none'))
    sys.exit(0 if ok and not mismatches and not more else 1)


if __name__ == '__main__':
    main()
