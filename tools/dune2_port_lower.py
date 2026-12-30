#!/usr/bin/env python3
"""Lowers C files of the recovered source (Borland C++ 3.1, large model)
to C17 for a 64-bit host that computes what Borland's code computed.

  python3 tools/dune2_port_lower.py --all [--version v107] [--compile]
      every C file of src/dune2 (or of the version), the header of the
      program's declarations, the header of the library routines, and
      the report, under build/port/v100 (or v107)
  python3 tools/dune2_port_lower.py FILE.c --out DIR [--source-root DIR]
      one file
  python3 tools/dune2_port_lower.py --hash-lines FILE FIRST LAST
      the sha256 that an adaptation of these lines must name
  python3 tools/dune2_port_lower.py --all --suggest-config
      prints the "omit" table for every function that cannot be lowered

docs/classic.md describes the rules and the configuration
(src/native/dos/adaptations.json).
"""
import argparse
import collections
import functools
import hashlib
import json
import os
import re
import subprocess
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

from pycparser import c_ast

import dune2_port_front as front
from dune2_port_emit import Lowerer
from dune2_port_types import LowerError, Rules, has_pointer

ROOT = Path(__file__).resolve().parents[1]
CONFIG = ROOT / 'src/native/dos/adaptations.json'
HOST_INCLUDE = ROOT / 'src/native/dos/include'
VERSIONS = {'v100': ['src/dune2'], 'v107': ['src/dune2-v107', 'src/dune2']}
GCC = ['gcc', '-std=c17', '-fsigned-char', '-fno-strict-aliasing', '-Wall', '-c']


def load_config(path):
    if path is None or not Path(path).is_file():
        return {}
    return json.loads(Path(path).read_text())


def dimension_value(value, sources):
    """A dimension of pointer_dimensions: a number, or the name of a macro
    that a header of the version defines as a number (the first of the
    version's folders that has it, as the compiler finds headers)."""
    if isinstance(value, int):
        return value
    for folder in sources.folders:
        for header in sorted((folder / 'include').glob('*.h')):
            match = re.search(r'^[ \t]*#[ \t]*define[ \t]+%s[ \t]+(\d+)\b' % re.escape(value),
                              header.read_bytes().decode('latin-1'), re.M)
            if match:
                return int(match.group(1))
    raise LowerError('pointer_dimensions: no header defines %s as a number' % value)


def lines_hash(lines):
    """sha256 of source lines, each ended by one LF."""
    return hashlib.sha256(''.join(line + '\n' for line in lines).encode('latin-1')).hexdigest()


def adapted_text(path, name, config, applied):
    """The text of a source file with the adaptations of the configuration
    applied. Each replaces whole lines; #line directives keep the numbers
    of the lines around it. Raises LowerError when the lines are not the
    ones the adaptation was written for."""
    text = Path(path).read_bytes().decode('latin-1').replace('\r\n', '\n')
    entries = [a for a in config.get('adaptations') or () if a['file'] == name]
    if not entries:
        return text
    lines = text.split('\n')
    for entry in sorted(entries, key=lambda a: -a['first_line']):
        first, last = entry['first_line'], entry['last_line']
        if not 1 <= first <= last <= len(lines):
            raise LowerError('adaptation of %s %d..%d: no such lines' % (name, first, last))
        found = lines_hash(lines[first - 1:last])
        if found != entry['sha256']:
            raise LowerError('adaptation of %s %d..%d: the source lines changed (sha256 %s, the adaptation names %s)'
                             % (name, first, last, found, entry['sha256']))
        replacement = entry['replacement']
        if isinstance(replacement, list):
            replacement = '\n'.join(replacement)
        block = ['#line %d "%s"' % (first, path)] + replacement.split('\n') + ['#line %d "%s"' % (last + 1, path)]
        lines[first - 1:last] = block
        applied.append(dict(file=name, first_line=first, last_line=last, reason=entry.get('reason', '')))
    return '\n'.join(lines)


class Sources:
    """The source folders of a version, searched first to last."""

    def __init__(self, folders):
        self.folders = [Path(f).resolve() for f in folders]

    def find(self, name):
        for folder in self.folders:
            if (folder / name).is_file():
                return folder / name
        return None

    def name_of(self, path):
        """The name of a file within the source folders, or None."""
        path = Path(path)
        for folder in self.folders:
            try:
                return str(path.resolve().relative_to(folder))
            except ValueError:
                continue
        return None

    def units(self):
        """Every C file that is compiled on its own: not one that another
        includes."""
        names = set()
        for folder in self.folders:
            names.update(str(p.relative_to(folder)) for p in folder.rglob('*.c') if 'static' not in p.parts)
        included = set()
        for name in names:
            text = self.find(name).read_bytes().decode('latin-1')
            for line in text.split('\n'):
                line = line.strip()
                if line.startswith('#include "') and line.rstrip().endswith('.c"'):
                    included.add(str(Path(name).parent / line.split('"')[1]))
        return sorted(names - included), sorted(included)

    def include_dirs(self):
        if len(self.folders) == 1:
            return [self.folders[0] / 'include', HOST_INCLUDE]
        return [self.staged_headers(), HOST_INCLUDE]

    def staged_headers(self):
        """One folder with the headers of all source folders, the first
        folder's in front: a header of a later folder that includes
        another must find the first folder's (the compiler looks beside
        the including file first). Links, so that #line and the report
        name the real files."""
        import hashlib
        key = hashlib.sha256('\n'.join(map(str, self.folders)).encode()).hexdigest()[:12]
        stage = ROOT / 'build/port/stage' / key / 'include'
        stage.mkdir(parents=True, exist_ok=True)
        wanted = {}
        for folder in reversed(self.folders):
            for header in (folder / 'include').rglob('*'):
                if header.is_file():
                    wanted[str(header.relative_to(folder / 'include'))] = header
        for name, header in wanted.items():
            link = stage / name
            if link.is_symlink() and Path(os.readlink(link)) == header:
                continue
            link.parent.mkdir(parents=True, exist_ok=True)
            try:
                if link.is_symlink() or link.exists():
                    link.unlink()
                link.symlink_to(header)
            except FileExistsError:
                pass
        return stage

    def quote_dirs(self, name):
        return [folder / Path(name).parent for folder in self.folders]


def relative_name(file_name):
    """How #line and the report name a file."""
    if file_name is None or file_name.startswith('<'):
        return None
    path = Path(file_name)
    try:
        return str(path.resolve().relative_to(ROOT))
    except ValueError:
        return path.name


@functools.lru_cache(None)       # asked for every node of the tree, of a few dozen files
def is_shim(file_name):
    if file_name is None:
        return False
    if file_name.startswith('<'):
        return True
    try:
        Path(file_name).resolve().relative_to(front.SHIMS)
        return True
    except ValueError:
        return False


def read_unit(path, name, sources, config, applied):
    text = adapted_text(path, name, config, applied)
    helpers = 'port_helpers.h' if (HOST_INCLUDE / 'port_helpers.h').is_file() and not config.get('_no_helpers') else None
    return front.parse(path, text, sources.include_dirs(), sources.quote_dirs(name), force_include=helpers)


def file_scope_names(job):
    """Names that a translation unit declares or defines outside the shim
    headers: the program's own."""
    name, folders, config_path = job
    sources = Sources(folders)
    config = load_config(config_path)
    try:
        tree, _, _ = read_unit(sources.find(name), name, sources, config, [])
    except (front.FrontError, LowerError):
        return set()
    names = set()
    for node in tree.ext:
        coord = node.coord
        if coord is None or is_shim(coord.file):
            continue
        if isinstance(node, c_ast.FuncDef):
            names.add(node.decl.name)
        elif isinstance(node, c_ast.Decl) and node.name:
            names.add(node.name)
    return names


HEADER = '''/* Generated by tools/dune2_port_lower.py from %s.
 * Do not edit: change the source, src/native/dos/adaptations.json or the tool. */
#include "dos_lower.h"
#include "%s"
#pragma pack(push, 1)
'''


def record_checks(lowerer):
    """Static assertions: every record of the file that holds no pointer has
    its DOS size and its fields their DOS offsets."""
    out = []
    for definition in lowerer.records:
        if definition.fields is None or definition.library or definition.name is None:
            continue
        if getattr(definition, 'local', False):
            continue
        kind = 'union' if definition.union else 'struct'
        entry = dict(record='%s %s' % (kind, definition.name), dos=definition.size, host=definition.host_size)
        lowerer.report['record_sizes'].append(entry)
        if definition.has_pointer:
            continue
        out.append('_Static_assert(sizeof(%s %s) == %d, "%s: size in DOS");'
                   % (kind, definition.name, definition.size, definition.name))
        for field in definition.fields:
            if field.width is None and field.name:
                out.append('_Static_assert(offsetof(%s %s, %s) == %d, "%s.%s: offset in DOS");'
                           % (kind, definition.name, field.name, field.offset, definition.name, field.name))
    return out


def statement_lines(lines, line):
    """The source lines of the statement that begins at a line: up to the
    first line with a semicolon or a brace."""
    last = line
    while last < len(lines) and not any(mark in lines[last - 1] for mark in ';{'):
        last += 1
    return lines[line - 1:last]


def statement_hash(lines, line):
    return hashlib.sha256('\n'.join(statement_lines(lines, line)).encode('latin-1')).hexdigest()


def order_table(name, path, config):
    """The entries of order_sites for a file, {(line, kind): [entry, ...]}
    in the order of the configuration. Each names the order in which the
    compiled code of the original evaluates the operands at one place, with
    the hash of the statement's lines; LowerError when the lines changed."""
    table = {}
    entries = [e for e in config.get('order_sites') or () if e['file'] == name]
    if not entries:
        return table
    lines = path.read_bytes().decode('latin-1').replace('\r\n', '\n').split('\n')
    for entry in entries:
        line = entry['line']
        if not 1 <= line <= len(lines):
            raise LowerError('order of %s %d: no such line' % (name, line))
        found = statement_hash(lines, line)
        if found != entry['sha256']:
            raise LowerError('order of %s %d: the source lines changed (sha256 %s, the table names %s)'
                             % (name, line, found, entry['sha256']))
        table.setdefault((line, entry['kind']), []).append(entry)
    return table


def lower_unit(name, sources, config, own_names, out_dir, library_header='dos_library.h', wrong=(), bounds=False):
    """Lowers one file. Returns its report (with 'status')."""
    Rules.wrong = frozenset(wrong)
    Rules.bounds = bool(bounds)
    path = sources.find(name)
    report = dict(file=name, source=relative_name(str(path)))
    skip = (config.get('skip_files') or {}).get(name)
    if skip:
        report.update(status='skipped', reason=skip)
        return report, None
    applied = []
    try:
        tree, dialect, warnings = read_unit(path, name, sources, config, applied)
    except (front.FrontError, LowerError) as error:
        report.update(status='failed', error=str(error))
        return report, None
    per_file = dict(config)
    try:
        per_file['pointer_dimensions'] = {pointer: dimension_value(value, sources) for pointer, value
                                          in (config.get('pointer_dimensions') or {}).items()}
    except LowerError as error:
        report.update(status='failed', error=str(error))
        return report, None
    omit = {}
    for key, value in (config.get('omit') or {}).items():
        omit[relative_name(str(sources.find(key))) if sources.find(key) else key] = value
    per_file['omit'] = omit
    try:
        per_file['order_table'] = order_table(name, path, config)
    except LowerError as error:
        report.update(status='failed', error=str(error))
        return report, None
    per_file['order_file'] = relative_name(str(path))
    lowerer = Lowerer(str(path), dialect, per_file, is_shim, relative_name, own_names)
    lowerer.exported_statics = statics_of_omitted(tree, omit.get(relative_name(str(path)), {}))
    body = lowerer.run(tree, str(path))
    # A function that was not translated has its own error, and that is
    # the cause to report: the entries of the order table that lie in it
    # are not counted against it.
    untranslated = [(entry['line'], entry['line'] + entry.get('lines', 1) - 1)
                    for entry in lowerer.report['functions'].values()
                    if entry['status'] == 'error' and entry.get('file') == per_file['order_file']]
    for (line, kind), entries in sorted(per_file['order_table'].items()):
        seen = lowerer.order_seen.get((line, kind), 0)
        if any(first <= line <= last for first, last in untranslated):
            continue
        if seen != len(entries):
            # An entry that names no place is as wrong as a changed line.
            report.update(status='failed', error='order of %s %d: the table has %d entries of kind %s, the '
                          'translator finds %d places where two operands can meet' % (name, line, len(entries), kind, seen))
            return report, None
    checks = record_checks(lowerer)
    text = HEADER % (relative_name(str(path)), library_header) + body
    if checks:
        text += '\n'.join(checks) + '\n'
    text += '#pragma pack(pop)\n'
    target = Path(out_dir) / name
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(text, encoding='latin-1')
    report.update(lowerer.report)
    report['output'] = str(target)
    report['adaptations'] = applied
    report['preprocessor'] = warnings.strip()
    report['exported_statics'] = sorted(lowerer.exported_statics)
    report['dialect'] = dict(interrupt=[list(x) for x in dialect.interrupt], huge=[list(x) for x in dialect.huge],
                             asm=len(dialect.asm), pragma=[p[2] for p in dialect.pragma
                                                           if relative_name(p[0]) == report['source']])
    functions = report['functions']
    errors = [f for f, e in functions.items() if e['status'] == 'error']
    report['status'] = 'errors' if errors or report.get('declaration_errors') else 'lowered'
    extra = dict(library_declarations=lowerer.library_declarations, library_records=lowerer.library_records,
                 external_declarations=lowerer.external_declarations)
    return report, extra


def statics_of_omitted(tree, omit):
    """File-scope statics that a left-out function names: they are emitted
    without static, so that its handwritten replacement can reach them."""
    if not omit:
        return set()
    statics = set()
    for node in tree.ext:
        decl = node.decl if isinstance(node, c_ast.FuncDef) else node
        if isinstance(decl, c_ast.Decl) and decl.name and 'static' in (decl.storage or []):
            statics.add(decl.name)
    used = set()

    class Finder(c_ast.NodeVisitor):
        def visit_ID(self, node):
            if node.name in statics:
                used.add(node.name)

    for node in tree.ext:
        if isinstance(node, c_ast.FuncDef) and node.decl.name in omit:
            Finder().visit(node.body)
    return used


def lower_job(job):
    name, folders, config_path, own_names, out_dir, library_header, wrong, bounds = job
    return lower_unit(name, Sources(folders), load_config(config_path), own_names, out_dir, library_header, wrong,
                      bounds)


def library_header_text(used, declarations, records):
    out = ['/* The Borland C++ 3.1 library routines and variables that the program uses,',
           ' * with Borland\'s prototypes for the large model in host types (size_t is',
           ' * uint16_t). Generated by tools/dune2_port_lower.py from the shim headers',
           ' * of src/native/dos/include/borland; do not edit. The records have the',
           ' * host\'s layout, not that of DOS. */',
           '#ifndef DOS_LIBRARY_H', '#define DOS_LIBRARY_H', '', '#include <stdarg.h>', '#include <stdint.h>', '']
    needed = '\n'.join(declarations[name] for name in used if name in declarations)
    chosen = set()
    while True:
        more = {name for name in records if name not in chosen
                and (name in needed or any(name in records[other] for other in chosen))}
        if not more:
            break
        chosen |= more
    for name in records:
        if name in chosen:
            out.append(records[name])
    out.append('')
    for name in sorted(used):
        if name in declarations:
            out.append(declarations[name])
    out += ['', '#endif', '']
    return '\n'.join(out)


def compile_check(path, include_dirs, extra=()):
    command = GCC + list(extra) + ['-I' + str(d) for d in include_dirs] + ['-o', '/dev/null', str(path)]
    run = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return run.returncode, run.stdout.decode('latin-1')


def compile_job(job):
    path, include_dirs = job
    return compile_check(path, include_dirs)


def program_header(sources, config, own_names, out_dir, library_header):
    """One header with the lowered declarations of every header of the
    program: records, constants, variables, routines."""
    names = []
    seen = set()
    for folder in sources.folders:
        for path in sorted((folder / 'include').glob('*.h')):
            if path.name not in seen:
                seen.add(path.name)
                names.append(path.name)
    order = ['dune2.h'] + [n for n in names if n != 'dune2.h']
    text = ''.join('#include "%s"\n' % n for n in order)
    pseudo = sources.folders[0] / 'include' / 'dune2_lowered.h'
    helpers = 'port_helpers.h' if (HOST_INCLUDE / 'port_helpers.h').is_file() else None
    tree, dialect, _ = front.parse(pseudo, text, sources.include_dirs(), [], force_include=helpers)
    lowerer = Lowerer(str(pseudo), dialect, config, is_shim, relative_name, own_names)
    body = lowerer.run(tree, str(pseudo))
    checks = record_checks(lowerer)
    out = ['/* The declarations of the program in host types: every record, constant,',
           ' * variable and routine that the headers of %s declare.' % relative_name(str(sources.folders[0] / 'include')),
           ' * Generated by tools/dune2_port_lower.py; do not edit. Records are packed',
           ' * as Borland packs them; one that holds a pointer is larger than in DOS',
           ' * (the report of the tool lists them). */',
           '#ifndef DUNE2_LOWERED_H', '#define DUNE2_LOWERED_H', '', '#include "dos_lower.h"',
           '#include "%s"' % library_header, '#pragma pack(push, 1)', body.rstrip('\n')]
    out += checks
    out += ['#pragma pack(pop)', '', '#endif', '']
    target = Path(out_dir) / 'include' / 'dune2_lowered.h'
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text('\n'.join(out), encoding='latin-1')
    report = dict(lowerer.report)
    report['errors'] = report.get('declaration_errors', [])
    return target, lowerer, report


def summary_lines(reports, compiled):
    lines = []
    counts = dict(lowered=0, errors=0, failed=0, skipped=0)
    for report in reports:
        counts[report['status']] += 1
        functions = report.get('functions', {})
        lowered = sum(1 for e in functions.values() if e['status'] == 'lowered')
        omitted = sorted(f for f, e in functions.items() if e['status'] == 'omitted')
        errors = sorted(f for f, e in functions.items() if e['status'] == 'error')
        state = report['status']
        if state == 'skipped':
            lines.append('%-28s skipped: %s' % (report['file'], report['reason']))
            continue
        if state == 'failed':
            lines.append('%-28s FAILED: %s' % (report['file'], report['error']))
            continue
        result = compiled.get(report['file'])
        gcc = '' if result is None else ('compiles' if result[0] == 0 and not result[1].strip()
                                         else 'compiles with warnings' if result[0] == 0 else 'DOES NOT COMPILE')
        text = '%-28s %3d functions lowered' % (report['file'], lowered)
        if omitted:
            text += ', %d left out' % len(omitted)
        if errors:
            text += ', %d NEED adaptations.json (%s)' % (len(errors), ', '.join(errors))
        if report.get('declaration_errors'):
            text += ', %d declarations failed' % len(report['declaration_errors'])
        if report.get('adaptations'):
            text += ', %d adaptations' % len(report['adaptations'])
        lines.append(text + ('; ' + gcc if gcc else ''))
    return lines, counts


def pool_directory():
    """A short directory for the socket of the process pool.

    The pool's server listens on $TMPDIR/pymp-XXXXXXXX/listener-XXXXXXXX,
    and the path of a socket has at most 107 bytes. Python 3.14 falls back
    to /tmp only from 81 bytes of TMPDIR on (it reckons with a shorter
    file name), so 76 to 80 bytes end in "AF_UNIX path too long"; older
    versions fail for every longer TMPDIR. Only that socket moves: the
    temporary files of this process and of the workers stay under TMPDIR."""
    import multiprocessing.util
    import tempfile
    if os.name == 'nt' or len(os.fsencode(tempfile.gettempdir())) + 14 + 18 <= 100:
        return
    saved = tempfile.tempdir
    for short in ('/tmp', '/var/tmp', '/dev/shm'):
        if os.path.isdir(short) and os.access(short, os.W_OK | os.X_OK):
            tempfile.tempdir = short
            try:
                multiprocessing.util.get_temp_dir()     # made once for the process and kept
            finally:
                tempfile.tempdir = saved
            return


def run_all(args):
    pool_directory()
    folders = [ROOT / f for f in VERSIONS[args.version]]
    sources = Sources(folders)
    config = load_config(args.config)
    out_dir = Path(args.out or ROOT / 'build/port' / args.version).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    units, included = sources.units()
    folder_names = [str(f) for f in folders]
    with ProcessPoolExecutor(max_workers=args.jobs) as pool:
        own_names = set()
        for names in pool.map(file_scope_names, [(u, folder_names, args.config) for u in units]):
            own_names |= names
        jobs = [(u, folder_names, args.config, own_names, str(out_dir), args.library_header, tuple(args.wrong),
                 args.bounds) for u in units]
        results = list(pool.map(lower_job, jobs))
    reports = [r for r, _ in results]
    used, declarations, records, externals = set(), {}, {}, {}
    for report, extra in results:
        used |= set(report.get('library', {}))
        if extra:
            declarations.update(extra['library_declarations'])
            records.update(extra['library_records'])
            for name, text in extra['external_declarations'].items():
                externals.setdefault(name, {}).setdefault(text, []).append(report['file'])
    include = out_dir / 'include'
    include.mkdir(exist_ok=True)
    (include / 'dos_library.h').write_text(library_header_text(sorted(used), declarations, records))
    header, header_lowerer, header_report = program_header(sources, config, own_names, out_dir, args.library_header)
    inconsistent = []
    for name, texts in sorted(externals.items()):
        header_text = header_lowerer.external_declarations.get(name)
        variants = set(texts) | ({header_text} if header_text else set())
        if len(variants) > 1 and not same_but_length(variants):
            inconsistent.append(dict(name=name, declarations=sorted(variants)))
    compiled = {}
    if args.compile:
        include_dirs = [include, HOST_INCLUDE] + [Path(d) for d in args.include]
        with ProcessPoolExecutor(max_workers=args.jobs) as pool:
            jobs = [(r['output'], include_dirs) for r in reports if 'output' in r]
            for report, result in zip([r for r in reports if 'output' in r], pool.map(compile_job, jobs)):
                compiled[report['file']] = result
                report['gcc'] = dict(status=result[0], output=result[1])
        probe = out_dir / 'include' / 'header_check.c'
        probe.write_text('#include "dune2_lowered.h"\n')
        compiled['include/dune2_lowered.h'] = compile_check(probe, include_dirs)
    lines, counts = summary_lines(reports, compiled)
    total = dict(files=len(units), included_files=included, **counts)
    functions = [e for r in reports for e in r.get('functions', {}).values()]
    total['functions'] = len(functions)
    total['functions_lowered'] = sum(1 for e in functions if e['status'] == 'lowered')
    total['functions_omitted'] = sum(1 for e in functions if e['status'] == 'omitted')
    total['functions_error'] = sum(1 for e in functions if e['status'] == 'error')
    total['pointer_sites'] = sum(len(r.get('pointer_sites', [])) for r in reports)
    total['order_sites'] = sum(len(r.get('order_sites', [])) for r in reports)
    total['reach_sites'] = sum(len(r.get('reach_sites', [])) for r in reports)
    total['checked_indexes'] = dict(sum((collections.Counter(r.get('checked_indexes', {})) for r in reports),
                                        collections.Counter()))
    total['unchecked_indexes'] = sum(len(r.get('unchecked_indexes', [])) for r in reports)
    total['operand_places'] = sum(sum(r.get('operand_places', {}).values()) for r in reports)
    total['conflict_places'] = sum(sum(r.get('conflict_places', {}).values()) for r in reports)
    total['dismissed_sites'] = sum(len(r.get('dismissed_sites', [])) for r in reports)
    total['format_sites'] = sum(len(r.get('format_sites', [])) for r in reports)
    total['adaptations'] = sum(len(r.get('adaptations', [])) for r in reports)
    if args.compile:
        total['compile_clean'] = sum(1 for k, v in compiled.items() if v[0] == 0 and not v[1].strip())
        total['compile_warnings'] = sum(1 for k, v in compiled.items() if v[0] == 0 and v[1].strip())
        total['compile_failed'] = sum(1 for k, v in compiled.items() if v[0] != 0)
    result = dict(version=args.version, config=str(args.config), total=total, files=reports,
                  header=dict(path=str(header), errors=header_report['errors'],
                              gcc=compiled.get('include/dune2_lowered.h')),
                  inconsistent_declarations=inconsistent,
                  library=sorted(used))
    (out_dir / 'report.json').write_text(json.dumps(result, indent=1, default=list))
    lines.append('')
    lines.append('header include/dune2_lowered.h: %d declarations failed%s' % (
        len(header_report['errors']),
        '' if not args.compile else '; ' + ('compiles' if compiled['include/dune2_lowered.h'][0] == 0
                                            and not compiled['include/dune2_lowered.h'][1].strip() else
                                            'gcc: ' + compiled['include/dune2_lowered.h'][1].strip()[:400])))
    lines.append('declarations that differ between files or from the header: %d' % len(inconsistent))
    lines.append(json.dumps(total))
    (out_dir / 'report.txt').write_text('\n'.join(lines) + '\n')
    for report in reports:
        for entry in report.get('adaptations', []):
            print('adaptation applied: %(file)s %(first_line)d..%(last_line)d: %(reason)s' % entry)
    print('\n'.join(lines))
    if args.suggest_config:
        print(json.dumps(suggest(reports), indent=2))
    bad = counts['failed'] + counts['errors'] + len(header_report['errors'])
    if args.compile:
        bad += total['compile_failed']
    return 1 if bad else 0


def same_but_length(variants):
    """Declarations of one array with and without its length agree."""
    import re
    return len({re.sub(r'\[\d*\]', '[]', v) for v in variants}) == 1


def suggest(reports):
    """The omit table for every function that the tool cannot lower."""
    table = {}
    for report in reports:
        for name, entry in sorted(report.get('functions', {}).items()):
            if entry['status'] in ('error', 'omitted') and entry.get('needs'):
                reason = '; '.join('%s (lines %s)' % (need['reason'], compact(need['lines'])) for need in entry['needs'])
                table.setdefault(report['file'], {})[name] = '%s; %d of %d lines' % (
                    reason, sum(len(n['lines']) for n in entry['needs']), entry['lines'])
    return table


def compact(lines):
    """A list of line numbers as ranges."""
    out, start, previous = [], None, None
    for line in lines:
        if start is None:
            start = previous = line
        elif line == previous + 1:
            previous = line
        else:
            out.append((start, previous))
            start = previous = line
    if start is not None:
        out.append((start, previous))
    return ', '.join('%d' % a if a == b else '%d..%d' % (a, b) for a, b in out)


def run_files(args):
    config = load_config(args.config)
    if args.no_helpers:
        config['_no_helpers'] = True
    status = 0
    for path in args.files:
        path = Path(path).resolve()
        if args.version and not args.source_root:
            # A file of a version: its headers may lie in another of the
            # version's folders.
            sources = Sources([ROOT / folder for folder in VERSIONS[args.version]])
            name = sources.name_of(path)
            if name is None:
                sys.exit('%s is not a file of %s' % (path, args.version))
        else:
            root = Path(args.source_root).resolve() if args.source_root else path.parent
            sources = Sources([root])
            name = str(path.relative_to(root))
        out_dir = Path(args.out or ROOT / 'build/port/files').resolve()
        Rules.wrong = frozenset(args.wrong)
        report, extra = lower_unit(name, sources, config, set(), out_dir, args.library_header, args.wrong,
                                   args.bounds)
        if extra is not None:
            include = out_dir / 'include'
            include.mkdir(parents=True, exist_ok=True)
            (include / 'dos_library.h').write_text(library_header_text(
                sorted(report.get('library', {})), extra['library_declarations'], extra['library_records']))
        (out_dir / name).parent.mkdir(parents=True, exist_ok=True)
        (out_dir / (name + '.json')).write_text(json.dumps(report, indent=1, default=list))
        lines, _ = summary_lines([report], {})
        print('\n'.join(lines))
        for entry in report.get('functions', {}).values():
            if entry['status'] == 'error':
                print('  %s:%d: %s' % (entry['file'], entry['line'], entry['error']))
        for entry in report.get('declaration_errors', []):
            print('  %s:%s: %s: %s' % (entry['file'], entry['line'], entry['name'], entry['error']))
        if report['status'] != 'lowered':
            status = 1
    return status


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('files', nargs='*')
    parser.add_argument('--all', action='store_true')
    parser.add_argument('--version', choices=sorted(VERSIONS),
                        help='v100 for --all unless given; with files: they are files of that version')
    parser.add_argument('--config', default=str(CONFIG))
    parser.add_argument('--out')
    parser.add_argument('--source-root')
    parser.add_argument('--include', action='append', default=[], help='further -I for --compile')
    parser.add_argument('--library-header', default='dos_library.h',
                        help='the header of the dos_ library routines that the output includes')
    parser.add_argument('--compile', action='store_true', help='compile every output with gcc')
    parser.add_argument('--jobs', type=int, default=os.cpu_count())
    parser.add_argument('--bounds', action='store_true', default=bool(os.environ.get('DUNE2_LOWER_BOUNDS')),
                        help='write a check of every index that is not a constant into the output (LOWER_BOUND_*, '
                             'LOWER_REACH_* of dos_lower.h; they report with -DDOS_LOWER_CHECK_BOUNDS). Also with '
                             'DUNE2_LOWER_BOUNDS set in the environment. Without it the text is as it was.')
    parser.add_argument('--wrong', action='append', default=[],
                        help='apply a deliberately wrong rule (rejection check of tests/native/lower)')
    parser.add_argument('--no-helpers', action='store_true', help='do not include port_helpers.h')
    parser.add_argument('--suggest-config', action='store_true')
    parser.add_argument('--hash-lines', nargs=3, metavar=('FILE', 'FIRST', 'LAST'))
    args = parser.parse_args()
    if args.hash_lines:
        path, first, last = args.hash_lines
        lines = Path(path).read_bytes().decode('latin-1').replace('\r\n', '\n').split('\n')
        print(lines_hash(lines[int(first) - 1:int(last)]))
        return 0
    if args.all:
        args.version = args.version or 'v100'
        return run_all(args)
    if not args.files:
        parser.error('name a file or give --all')
    return run_files(args)


if __name__ == '__main__':
    sys.exit(main())
