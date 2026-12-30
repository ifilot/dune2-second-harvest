"""Front end of the lowering translator (tools/dune2_port_lower.py).

Reads one C file of the recovered source in the Borland C++ 3.1 dialect:
runs the host preprocessor with Borland's predefined macros and the shim
headers of src/native/dos/include/borland, takes the words of the
dialect out of the text (far, near, huge, interrupt, _seg, cdecl, asm
statements, #pragma lines) while recording where they stood, and parses
the rest with pycparser.

The preprocessed text keeps its line markers, so every node of the tree
knows the file and line of the original source.
"""
import re
import subprocess
from pathlib import Path

import pycparser
from pycparser import c_ast

ROOT = Path(__file__).resolve().parents[1]
SHIMS = ROOT / 'src/native/dos/include/borland'

# What Borland C++ 3.1 defines for bcc -ml (C, not C++).
PREDEFINED = ['-D__BORLANDC__=0x0410', '-D__TURBOC__=0x0410', '-D__LARGE__=1',
              '-D__MSDOS__=1', '-D__CDECL__=1']

PSEUDO_REGISTERS = ('_AX _BX _CX _DX _SI _DI _BP _SP _CS _DS _ES _SS _FLAGS '
                    '_AL _AH _BL _BH _CL _CH _DL _DH').split()

PRELUDE = ('# 1 "<lower-prelude>"\n'
           'extern unsigned _AX, _BX, _CX, _DX, _SI, _DI, _BP, _SP, _CS, _DS, _ES, _SS, _FLAGS;\n'
           'extern unsigned char _AL, _AH, _BL, _BH, _CL, _CH, _DL, _DH;\n'
           'typedef unsigned __dos_seg;\n'
           'void __dos_asm(void);\n')

TOKEN = re.compile(r'''
      (?P<str>L?"(?:[^"\\\n]|\\.)*")
    | (?P<chr>L?'(?:[^'\\\n]|\\.)*')
    | (?P<id>[A-Za-z_]\w*)
    | (?P<num>\.?\d(?:[eEpP][+-]|[\w.])*)
    | (?P<nl>\n)
    | (?P<ws>[ \t\r\f\v]+)
    | (?P<op>.)
''', re.X)


class FrontError(Exception):
    pass


def preprocess(text, include_dirs, quote_dirs=(), defines=()):
    """The text after the host preprocessor, with line markers. The text
    comes on standard input, so that an adapted copy can stand for the
    file; quote_dirs are searched for #include "..." before include_dirs."""
    command = ['gcc', '-E', '-nostdinc', '-undef', '-std=gnu89', '-x', 'c',
               '-fno-extended-identifiers', '-Wno-endif-labels']
    command += PREDEFINED + ['-D' + d for d in defines]
    for directory in quote_dirs:
        command += ['-iquote', str(directory)]
    command += ['-I' + str(SHIMS)] + ['-I' + str(d) for d in include_dirs]
    command.append('-')
    run = subprocess.run(command, input=text.encode('latin-1'), stdout=subprocess.PIPE,
                         stderr=subprocess.PIPE, cwd=str(SHIMS))
    if run.returncode:
        raise FrontError('preprocessor: ' + run.stderr.decode('latin-1').strip())
    return run.stdout.decode('latin-1'), run.stderr.decode('latin-1')


class Dialect:
    """The words of the Borland dialect found in a preprocessed text.

    Each list holds (file, line) pairs; the tool joins them with the
    declarations and functions of the tree by position."""

    def __init__(self):
        self.far = 0
        self.near = []
        self.huge = []
        self.interrupt = []
        self.seg = []
        self.asm = []           # (file, line, text)
        self.pragma = []        # (file, line, text)


def strip_dialect(text):
    """Returns the text for pycparser and the Dialect record.

    Lines keep their numbers: what is removed is replaced by spaces."""
    dialect = Dialect()
    out = []
    filename, line = '<unknown>', 1
    at_line_start = True
    pos = 0
    length = len(text)
    while pos < length:
        if at_line_start:
            end = text.find('\n', pos)
            if end < 0:
                end = length
            row = text[pos:end]
            marker = re.match(r'\s*#\s*(?:line\s+)?(\d+)\s+"((?:[^"\\]|\\.)*)"', row)
            if marker:
                line = int(marker.group(1)) - 1
                filename = marker.group(2)
                out.append(row)
                pos = end
                at_line_start = False
                continue
            pragma = re.match(r'\s*#\s*pragma\b(.*)', row)
            if pragma:
                dialect.pragma.append((filename, line, pragma.group(1).strip()))
                pos = end
                at_line_start = False
                continue
        match = TOKEN.match(text, pos)
        kind = match.lastgroup
        word = match.group()
        pos = match.end()
        if kind == 'nl':
            line += 1
            at_line_start = True
            out.append(word)
            continue
        at_line_start = False
        if kind != 'id':
            out.append(word)
            continue
        if word in ('far', '_far', '__far', 'cdecl', '_cdecl', '__cdecl', '_Cdecl'):
            dialect.far += word.endswith('far')
            out.append(' ' * len(word))
        elif word in ('near', '_near', '__near'):
            dialect.near.append((filename, line))
            out.append(' ' * len(word))
        elif word in ('huge', '_huge', '__huge'):
            dialect.huge.append((filename, line))
            out.append(' ' * len(word))
        elif word in ('interrupt', '_interrupt', '__interrupt'):
            dialect.interrupt.append((filename, line))
            out.append(' ' * len(word))
        elif word in ('_seg', '__seg'):
            # "void _seg *" is the segment half of a far pointer: a word.
            dialect.seg.append((filename, line))
            before = ''.join(out)
            head = re.search(r'\bvoid\s*$', before)
            tail = re.match(r'\s*\*', text[pos:])
            if not head or not tail:
                raise FrontError('%s:%d: _seg outside "void _seg *"' % (filename, line))
            del out[:]
            out.append(before[:head.start()] + '__dos_seg')
            pos += tail.end()
        elif word in ('asm', '_asm', '__asm'):
            # One statement: to the semicolon or the end of the line, or a
            # block in braces.
            rest = re.match(r'[ \t]*\{', text[pos:])
            if rest:
                end = text.find('}', pos)
                if end < 0:
                    raise FrontError('%s:%d: asm block without end' % (filename, line))
                body = text[pos + rest.end():end]
                end += 1
            else:
                end = pos
                while end < length and text[end] not in ';\n':
                    end += 1
                body = text[pos:end]
                if end < length and text[end] == ';':
                    end += 1
            dialect.asm.append((filename, line, ' '.join(body.split())))
            newlines = text[pos:end].count('\n')
            out.append('__dos_asm();' + '\n' * newlines)
            line += newlines
            pos = end
        else:
            out.append(word)
    return ''.join(out), dialect


def parse(path, text, include_dirs, quote_dirs=(), defines=(), force_include=None):
    """Tree, Dialect and preprocessor warnings of one source file, given
    its text (the file's own, or an adapted copy)."""
    head = '#include "%s"\n' % force_include if force_include else ''
    text = '%s#line 1 "%s"\n%s' % (head, path, text)
    processed, warnings = preprocess(text, include_dirs, quote_dirs, defines)
    plain, dialect = strip_dialect(processed)
    parser = pycparser.CParser()
    try:
        tree = parser.parse(PRELUDE + plain, filename=str(path))
    except Exception as error:      # pycparser raises its own ParseError
        raise FrontError('parse: %s' % error)
    return tree, dialect, warnings
