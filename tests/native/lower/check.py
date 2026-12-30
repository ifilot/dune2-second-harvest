#!/usr/bin/env python3
"""Differential test of the lowering translator, tools/dune2_port_lower.py.

Each test program (cases/*.c, and the tables that generate.py writes) is
compiled and run by Borland C++ 3.1 under DOSBox; its output is the
fixture fixtures/NAME.OUT. The check lowers the same source with the
tool, compiles the result with the host compiler, runs it, and requires
the same output.

  python3 tests/native/lower/check.py
      compares with the fixtures (no DOSBox). Each program is built three
      times: -O0, -O2, and -O1 with the sanitizer for undefined behaviour,
      which must stay silent.
  python3 tests/native/lower/check.py --regenerate
      runs Borland under DOSBox and writes the fixtures and MANIFEST.json
  python3 tests/native/lower/check.py --reject
      the rejection check: with each deliberately wrong rule the
      comparison of its program must fail
  python3 tests/native/lower/check.py --verbose NAME
      both outputs of one generated program with every result printed,
      and their difference (runs Borland)
  python3 tests/native/lower/check.py --mingw
      compiles every lowered program with x86_64-w64-mingw32-gcc as well
      (not run)

A fixture is used only when MANIFEST.json has the sha256 of the source it
was made from.
"""
import argparse
import difflib
import hashlib
import json
import concurrent.futures
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(HERE))

import dune2_port_borland
import generate

BUILD = ROOT / 'build/port/lowertest'
FIXTURES = HERE / 'fixtures'
LOWER = [sys.executable, str(ROOT / 'tools/dune2_port_lower.py'), '--no-helpers', '--config', '/nonexistent']
GCC = ['gcc', '-std=c17', '-fsigned-char', '-fno-strict-aliasing', '-Wall', '-x', 'c']
MODES = [('O0', ['-O0']), ('O2', ['-O2']),
         ('ubsan', ['-O1', '-fsanitize=undefined', '-fno-sanitize-recover=undefined'])]

# rule, how it is switched on, a program whose comparison must then fail
REJECTIONS = [
    ('no-wrap16', ['--wrong', 'no-wrap16'], [], 'ARITH1'),
    ('ushort-int', ['--wrong', 'ushort-int'], [], 'ARITH1'),
    ('decimal-unsigned', ['--wrong', 'decimal-unsigned'], [], 'CONSTS'),
    ('args-left', ['--wrong', 'args-left'], [], generate.order_program_with('R(f2(n(1), n(2)));')),
    ('order-left', ['--wrong', 'order-left'], [], generate.order_program_with('R(g + setg(5));')),
    ('no-bytes', ['--wrong', 'no-bytes'], [], 'ARITH3'),
    ('shift count as C has it', [], ['-DLOWER_WRONG_SHIFT'], 'SHIFTS'),
]


def sha(data):
    return hashlib.sha256(data).hexdigest()


def sources():
    """{NAME: text} of every test program, DOS names."""
    out = {}
    for path in sorted((HERE / 'cases').glob('*.c')):
        out[path.stem.upper()] = path.read_text()
    for name, text in generate.programs().items():
        out[name.rsplit('.', 1)[0]] = text
    return out


def stage(programs):
    """Writes the programs as NAME.C; returns the directory."""
    directory = BUILD / 'src'
    directory.mkdir(parents=True, exist_ok=True)
    for name, text in programs.items():
        path = directory / (name + '.C')
        if not path.exists() or path.read_text() != text:
            path.write_text(text)
    return directory


def lower(name, source_dir, out_dir, options=()):
    run = subprocess.run(LOWER + list(options) + [str(source_dir / (name + '.C')), '--out', str(out_dir)],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return run.returncode, run.stdout.decode('latin-1')


def build_and_run(name, out_dir, flags, compiler_options=(), define=()):
    exe = out_dir / (name + '.' + flags[0])
    command = GCC + list(flags[1]) + list(compiler_options) + list(define) + [
        '-I' + str(out_dir / 'include'), '-I' + str(ROOT / 'src/native/dos/include'),
        str(out_dir / (name + '.C')), str(HERE / 'support.c'), '-o', str(exe)]
    done = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    messages = done.stdout.decode('latin-1')
    if done.returncode:
        return None, messages
    run = subprocess.run([str(exe)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=120)
    text = run.stdout.decode('latin-1')
    if run.stderr:
        text += '\n[stderr] ' + run.stderr.decode('latin-1')
    return text, messages


def first_difference(expected, found):
    a, b = expected.split('\n'), found.split('\n')
    for index in range(max(len(a), len(b))):
        x = a[index] if index < len(a) else '<end>'
        y = b[index] if index < len(b) else '<end>'
        if x != y:
            return 'line %d\n    Borland: %s\n    host:    %s' % (index + 1, x, y)
    return ''


def compare(name, programs, source_dir, manifest, lower_options=(), compiler_options=[], quiet=False,
            modes=MODES, say=print):
    """Number of lines compared, or None on a difference."""
    out_dir = BUILD / ('host' + ''.join(o for o in lower_options if not o.startswith('--')).replace('-', '_'))
    out_dir.mkdir(parents=True, exist_ok=True)
    fixture = FIXTURES / (name + '.OUT')
    entry = manifest.get(name)
    if entry is None or not fixture.exists():
        say('%-8s no fixture: run check.py --regenerate' % name)
        return None
    if entry['source_sha256'] != sha(programs[name].encode()):
        say('%-8s the fixture is not from this source: run check.py --regenerate' % name)
        return None
    expected = fixture.read_text()
    code, text = lower(name, source_dir, out_dir, lower_options)
    if code:
        if not quiet:
            say('%-8s NOT LOWERED\n%s' % (name, text))
        return None
    opened = name.startswith('OPEN')
    if opened:
        # Shapes the translator leaves to the host compiler: a line may
        # differ where the translator has reported the shape.
        report = json.loads((out_dir / (name + '.C.json')).read_text())
        reported = {site['line'] for site in report['order_sites'] if 'not established' in site['handled']}
        source_lines = generate.order_programs()[1][name]
        differing = set()
    for mode in modes:
        found, messages = build_and_run(name, out_dir, mode, compiler_options + (['-w'] if opened else []))
        if found is None:
            if not quiet:
                say('%-8s %s: DOES NOT COMPILE\n%s' % (name, mode[0], messages[:3000]))
            return None
        if messages.strip() and not quiet:
            say('%-8s %s: compiler messages\n%s' % (name, mode[0], messages[:2000]))
        if opened:
            a, b = expected.split('\n'), found.split('\n')
            if len(a) != len(b):
                say('%-8s %s: %d lines for Borland\'s %d' % (name, mode[0], len(b), len(a)))
                return None
            for index in range(len(a) - 1):
                if a[index] != b[index]:
                    differing.add(index)
                    if source_lines[index] not in reported:
                        say('%-8s %s: line %d differs and the translator did not report the shape\n'
                              '    Borland: %s\n    host:    %s' % (name, mode[0], index + 1, a[index], b[index]))
                        return None
        elif found != expected:
            if not quiet:
                say('%-8s %s: DIFFERENT at %s' % (name, mode[0], first_difference(expected, found)))
            return None
    if opened and not quiet:
        say('%-8s %5d lines, %d differ from Borland\'s, each a shape reported as not established'
              % (name, expected.count('\n'), len(differing)))
    return expected.count('\n')


def regenerate(programs, source_dir, only=None):
    names = [n for n in programs if only is None or n in only]
    dos = BUILD / 'dos'
    manifest = json.loads((FIXTURES / 'MANIFEST.json').read_text()) if (FIXTURES / 'MANIFEST.json').exists() else {}
    status = 0
    # A few programs to a DOSBox run keep one failure from costing the rest.
    for start in range(0, len(names), 6):
        batch = names[start:start + 6]
        results = dune2_port_borland.run([source_dir / (n + '.C') for n in batch], dos)
        for name in batch:
            text = results[name]
            messages = (dos / (name + '.TXT')).read_bytes().decode('latin-1') if (dos / (name + '.TXT')).exists() else ''
            if text is None or '\nError ' in messages.replace('\r', ''):
                print('%-8s Borland gave no output:\n%s' % (name, messages))
                status = 1
                continue
            FIXTURES.mkdir(exist_ok=True)
            (FIXTURES / (name + '.OUT')).write_text(text)
            warnings = [line for line in messages.replace('\r', '').split('\n') if line.startswith(('Warning', 'Error'))]
            manifest[name] = dict(source_sha256=sha(programs[name].encode()), output_sha256=sha(text.encode()),
                                  lines=text.count('\n'), borland_warnings=len(warnings))
            print('%-8s %d lines from Borland, %d warnings' % (name, text.count('\n'), len(warnings)))
    for name in list(manifest):
        if name not in programs:
            del manifest[name]
            if (FIXTURES / (name + '.OUT')).exists():
                (FIXTURES / (name + '.OUT')).unlink()
    (FIXTURES / 'MANIFEST.json').write_text(json.dumps(manifest, indent=1, sort_keys=True) + '\n')
    return status


def verbose(name, programs, source_dir):
    dos = BUILD / 'dosv'
    results = dune2_port_borland.run([source_dir / (name + '.C')], dos, options='-ml -DVERBOSE')
    expected = results[name]
    if expected is None:
        print((dos / (name + '.TXT')).read_bytes().decode('latin-1'))
        return 1
    out_dir = BUILD / 'hostv'
    out_dir.mkdir(parents=True, exist_ok=True)
    text = '#define VERBOSE 1\n' + programs[name]
    (out_dir / 'src').mkdir(exist_ok=True)
    (out_dir / 'src' / (name + '.C')).write_text(text)
    code, messages = lower(name, out_dir / 'src', out_dir)
    if code:
        print(messages)
        return 1
    found, messages = build_and_run(name, out_dir, MODES[0])
    (out_dir / (name + '.borland')).write_text(expected)
    (out_dir / (name + '.host')).write_text(found or messages)
    a, b = expected.split('\n'), (found or '').split('\n')
    count = 0
    for x, y in zip(a, b):
        if x != y:
            count += 1
            if count <= 12:
                print('Borland: %s\nhost:    %s' % (x[:1500], y[:1500]))
    print('%d lines differ of %d' % (count, len(a)))
    return 1 if count else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('names', nargs='*', help='only these programs')
    parser.add_argument('--regenerate', action='store_true')
    parser.add_argument('--reject', action='store_true')
    parser.add_argument('--verbose', metavar='NAME')
    parser.add_argument('--mingw', action='store_true')
    parser.add_argument('--jobs', type=int, default=os.cpu_count() or 2)
    args = parser.parse_args()
    programs = sources()
    source_dir = stage(programs)
    only = {n.upper() for n in args.names} or None
    if args.verbose:
        return verbose(args.verbose.upper(), programs, source_dir)
    if args.regenerate:
        return regenerate(programs, source_dir, only)
    manifest = json.loads((FIXTURES / 'MANIFEST.json').read_text()) if (FIXTURES / 'MANIFEST.json').exists() else {}
    status = 0
    if args.reject:
        for rule, lower_options, compiler_options, name in REJECTIONS:
            good = compare(name, programs, source_dir, manifest, modes=MODES[:1])
            bad = compare(name, programs, source_dir, manifest, lower_options, compiler_options, quiet=True,
                          modes=MODES[:1])
            ok = good is not None and bad is None
            print('reject %-26s %-8s %s' % (rule, name, 'rejected' if ok else 'NOT REJECTED' if good is not None
                                             else 'the right rule fails too'))
            status |= not ok
        return status
    total = 0
    chosen = [name for name in programs if not only or name in only]

    def one(name):
        said = []
        lines = compare(name, programs, source_dir, manifest, say=said.append)
        if lines is not None and not name.startswith('OPEN'):
            said.append('%-8s %5d lines equal to Borland\'s (-O0, -O2, -O1 with the sanitizer)' % (name, lines))
        if lines is not None and args.mingw:
            out_dir = BUILD / 'host'
            done = subprocess.run(['x86_64-w64-mingw32-gcc'] + GCC[1:] + ['-c', '-o', os.devnull,
                                   '-I' + str(out_dir / 'include'), '-I' + str(ROOT / 'src/native/dos/include'),
                                   str(out_dir / (name + '.C'))], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            if done.returncode or done.stdout.strip():
                said.append('%-8s MinGW: %s' % (name, done.stdout.decode('latin-1')[:2000]))
                if done.returncode:
                    lines = None
        return lines, said

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for lines, said in pool.map(one, chosen):
            print('\n'.join(said))
            if lines is None:
                status = 1
            else:
                total += lines
    print('%s: %d lines in %d programs' % ('FAILED' if status else 'passed', total,
                                           len([n for n in programs if not only or n in only])))
    return status


if __name__ == '__main__':
    sys.exit(main())
