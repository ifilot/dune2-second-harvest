#!/usr/bin/env python3
"""Checks that src/native/dos/adaptations.json applies to the sources.

  python3 tests/native/dos/adaptations_check.py
  (ADAPTATIONS=FILE checks another file in place of adaptations.json)

  - the lines of every entry hash as recorded, no two entries of a file
    overlap, every omitted function and skipped file exists;
  - a copy of the translator, run over all of src/dune2 with the file and
    the prototypes of replace/port_helpers.txt, lowers every function, and
    gcc -std=c17 -fsigned-char -fsyntax-only takes its output for every
    file that an entry or an omission touches;
  - every helper that a replacement text calls has its prototype in
    port_helpers.txt and its definition in the file named there, and the
    definition agrees with the prototype as the translator emits it;
  - no symbol is defined both by a translated file and by src/native/dos,
    except those listed in TWICE;
  - a changed line inside any entry makes the translator refuse the file.

The translator is taken from the folder $PORT_LOWER, else from this
repository, else from build/port-lower-copy (a copy of another worker's).
It and its include folder are copied into build/dune2/port_adapt, where the
prototypes are added to port_helpers.h.  Needs pycparser and gcc, nm."""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import builds  # noqa: E402
from adaptations_text import CONFIG, ROOT, config  # noqa: E402

HOST = ROOT / 'src/native/dos'
HELPERS = HOST / 'replace/port_helpers.txt'
WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/port_adapt'))
# Both forms of the two functions of game/math.c exist: the adapted bodies
# and replace/game/math.c.  A link takes one of them.
TWICE = {'Fixed_To_Cardinal', 'Cardinal_To_Fixed'}
failures = []


def check(ok, what):
    if not ok:
        failures.append(what)
        print('FAIL: %s' % what)


def run(*command, **options):
    return subprocess.run([str(c) for c in command], capture_output=True, text=True,
                          errors='replace', **options)


def source_lines(name):
    return (ROOT / 'src/dune2' / name).read_bytes().decode('latin-1').replace('\r\n', '\n').split('\n')


def translator():
    for folder in (os.environ.get('PORT_LOWER'), ROOT, ROOT / 'build/port-lower-copy'):
        if folder and (Path(folder) / 'tools/dune2_port_lower.py').is_file():
            return Path(folder).resolve()
    print('NOT RUN: no tools/dune2_port_lower.py; name its folder in PORT_LOWER')
    sys.exit(77)                        # run_all.py: not run


def helper_list():
    """[(name, defining file, prototype line)] of port_helpers.txt."""
    out, defined_in = [], None
    for line in HELPERS.read_text().split('\n'):
        match = re.match(r'/\* defined in (\S+) \*/', line)
        if match:
            defined_in = match.group(1)
            continue
        match = re.match(r'[\w ].*?\b(\w+)\(.*\);$', line)
        if match:
            check(defined_in is not None, '%s: no defining file named' % match.group(1))
            out.append((match.group(1), defined_in, line))
    return out


def prepare(source):
    tree = WORK / 'tree'
    shutil.rmtree(WORK, ignore_errors=True)
    (tree / 'tools').mkdir(parents=True)
    for tool in (source / 'tools').glob('dune2_port_*.py'):
        shutil.copy(tool, tree / 'tools')
    shutil.copytree(source / 'src/native/dos/include', tree / 'src/native/dos/include')
    (tree / 'src/dune2').symlink_to(ROOT / 'src/dune2')
    header = tree / 'src/native/dos/include/port_helpers.h'
    text = header.read_text()
    missing = [line for _, _, line in helper_list() if line not in text]
    # The translator run by hand reads the header of the repository: a
    # prototype that is only in port_helpers.txt is "called without a
    # declaration" there. The copy below is still completed, so that the
    # rest of this check says what else is wrong.
    check(not missing, 'port_helpers.h lacks %d prototypes of port_helpers.txt: %s'
          % (len(missing), ', '.join(re.search(r'(\w+)\(', line).group(1) for line in missing)))
    head, mark, tail = text.rpartition('#endif')
    assert mark
    header.write_text(head + '\n'.join(missing) + '\n' + mark + tail)
    return tree


def check_entries(data):
    seen = {}
    for entry in data['adaptations']:
        name, first, last = entry['file'], entry['first_line'], entry['last_line']
        for key in ('id', 'reason', 'proof', 'replacement', 'sha256'):
            check(key in entry, '%s %d: no %s' % (name, first, key))
        for other_first, other_last, other in seen.setdefault(name, []):
            check(last < other_first or first > other_last,
                  '%s: entries %s and %s overlap' % (name, other, entry['id']))
        seen[name].append((first, last, entry['id']))
    for name, functions in data['omit'].items():
        text = '\n'.join(source_lines(name))
        for function in functions:
            check(re.search(r'^\w[^\n;(]*\b%s\(' % function, text, re.M),
                  'omit: %s has no function %s' % (name, function))
    for name in data['skip_files']:
        check((ROOT / 'src/dune2' / name).is_file(), 'skip_files: no file %s' % name)
    declared = ''.join((ROOT / 'src/dune2' / p).read_text(encoding='latin-1')
                       for p in ('include/g_data.h', 'include/e_time.h', 'include/e_input.h',
                                 'include/e_data.h', 'include/g_flow.h')
                       if (ROOT / 'src/dune2' / p).is_file())
    for name in data['service_reads']:
        check(re.search(r'\b%s\b' % name, declared), 'service_reads: %s is not declared' % name)
    print('entries: %d in %d files, %d functions omitted, %d files skipped, %d service reads'
          % (len(data['adaptations']), len(seen), sum(map(len, data['omit'].values())),
             len(data['skip_files']), len(data['service_reads'])))


def check_refusal(tree, data):
    """The translator's own function, on the sources with one line changed."""
    sys.path.insert(0, str(tree / 'tools'))
    import dune2_port_lower as lower
    refused = 0
    for entry in data['adaptations']:
        name = entry['file']
        good = WORK / 'changed' / name
        good.parent.mkdir(parents=True, exist_ok=True)
        lines = source_lines(name)
        try:
            good.write_text('\n'.join(lines), encoding='latin-1')
            lower.adapted_text(good, name, data, [])
        except Exception as error:  # noqa: BLE001
            check(False, '%s: the unchanged source is refused: %s' % (name, error))
            continue
        lines[entry['last_line'] - 1] += ' '
        good.write_text('\n'.join(lines), encoding='latin-1')
        try:
            lower.adapted_text(good, name, data, [])
            check(False, '%s %s: a changed line is not noticed' % (name, entry['id']))
        except Exception as error:  # noqa: BLE001
            check('source lines changed' in str(error), str(error))
            refused += 1
    print('changed source line: refused for %d of %d entries' % (refused, len(data['adaptations'])))


def translation_key(tree, *files):
    """Of all that the translation of a tree is made from, and of the programs."""
    import pycparser
    total = hashlib.sha256(repr((sys.version, pycparser.__version__, run('gcc', '--version').stdout,
                                 os.environ.get('DUNE2_LOWER_BOUNDS'))).encode())
    for path in (Path(__file__), *files):
        total.update(hashlib.sha256(Path(path).read_bytes()).digest())
    for folder in ('tools', 'src/native/dos/include', 'src/dune2'):
        total.update(builds.digest((tree / folder).resolve()).encode())
    return total.hexdigest()[:20]


def keep(tree, name, files, make, anew=False):
    """The translation that make() leaves in the tree. A dozen checks ask for
    the same: one that is good, make() says, is kept in the shared folder
    (builds.py) and copied for the next that has the same sources, tools and
    files of settings, as long as its files have the digest written down with
    them. Returns the folder, and whether it was there."""
    out, kept = tree / 'build/port/v100', builds.SHARED / name
    folder = kept / translation_key(tree, *files)       # before make(), which leaves files of Python in tools
    good = anew and make()      # not in the lock: the others need not wait for it
    with builds.locked(name):
        made = folder.with_suffix('.txt')
        if not anew and folder.is_dir() and made.is_file() and made.read_text() == builds.digest(folder):
            os.utime(made)
            shutil.rmtree(out, ignore_errors=True)
            shutil.copytree(folder, out, copy_function=shutil.copyfile)
            report = out / 'report.json'
            report.write_text(report.read_text().replace('@TREE@', str(tree)))
            return out, True
        if good or not anew and make():
            kept.mkdir(exist_ok=True)
            made.unlink(missing_ok=True)
            shutil.rmtree(folder, ignore_errors=True)
            shutil.copytree(out, folder)
            report = folder / 'report.json'
            report.write_text(report.read_text().replace(str(tree), '@TREE@'))
            made.write_text(builds.digest(folder))
            for path in sorted(kept.glob('*.txt'), key=lambda p: p.stat().st_mtime)[:-builds.KEPT]:
                shutil.rmtree(path.with_suffix(''), ignore_errors=True)
                path.unlink()
    return out, False


def check_translation(tree, data, anew=False):
    """Translate the tree and judge it, or take what has passed (keep). This
    check itself makes it anew."""
    def make():
        before = len(failures)
        make_translation(tree, data)
        return len(failures) == before
    out, there = keep(tree, 'checked', [CONFIG], make, anew)
    if there:
        print('translator: %(lowered)d files, %(adaptations)d adaptations, as checked before'
              % json.loads((out / 'report.json').read_text())['total'])
    return out


def make_translation(tree, data):
    out = tree / 'build/port/v100'
    result = run(sys.executable, 'tools/dune2_port_lower.py', '--all', '--compile',
                 '--config', CONFIG, cwd=tree)
    if not (out / 'report.json').is_file():
        sys.exit('FAIL: the translator did not run\n' + result.stdout + result.stderr)
    total = json.loads((out / 'report.json').read_text())['total']
    omitted = sum(map(len, data['omit'].values()))
    check(result.returncode == 0, 'translator: exit %d' % result.returncode)
    for key, value in (('adaptations', len(data['adaptations'])), ('functions_error', 0),
                       ('errors', 0), ('failed', 0), ('compile_failed', 0),
                       ('functions_omitted', omitted)):
        check(total[key] == value, 'translator: %s is %s, not %s' % (key, total[key], value))
    print('translator: %(lowered)d files and %(functions_lowered)d of %(functions)d functions lowered, '
          '%(adaptations)d adaptations, %(functions_omitted)d functions left out' % total)
    touched = sorted({e['file'] for e in data['adaptations']} | set(data['omit']))
    include = tree / 'src/native/dos/include'
    good = 0
    for name in touched:
        output = out / name
        if not output.is_file():
            check(False, '%s: no output' % name)
            continue
        gcc = run('gcc', '-std=c17', '-fsigned-char', '-fsyntax-only', '-I', out / 'include',
                  '-I', include, output)
        check(gcc.returncode == 0, '%s: gcc\n%s' % (name, gcc.stderr[:2000]))
        good += gcc.returncode == 0
    print('gcc -fsyntax-only: %d of %d touched files' % (good, len(touched)))
    return out


def check_helpers(out, data):
    helpers = helper_list()
    text = '\n'.join(e['replacement'] if isinstance(e['replacement'], str)
                     else '\n'.join(e['replacement']) for e in data['adaptations'])
    called = set(re.findall(r'\b([a-z]\w*)\s*\(', text))
    host_text = {p: p.read_text(encoding='latin-1') for p in sorted(HOST.rglob('*.c'))}
    # routines of the program that src/native/dos has in place of its
    # assembly are declared by the program's own headers
    program = ''.join(p.read_text(encoding='latin-1')
                      for p in (ROOT / 'src/dune2/include').glob('*.h'))
    for word in called:
        if re.search(r'\b%s\s*\(' % word, program):
            continue
        definition = re.compile(r'^(?!static\b|extern\b)\w[\w \*]*\b%s\([^;]*\)\s*\{' % word, re.M)
        if any(definition.search(body) for body in host_text.values()):
            check(word in {n for n, _, _ in helpers}, 'no prototype of %s in port_helpers.txt' % word)
    # a helper may serve the entries of v1.07 alone (H2, H3)
    later = json.loads((HOST / 'adaptations-v107.json').read_text())
    anywhere = called | set(re.findall(r'\b([a-z]\w*)\s*\(', json.dumps(later)))
    outputs = [p.read_text(encoding='latin-1') for p in out.rglob('*.c')]
    good = 0
    for name, defined_in, _ in helpers:
        check(name in anywhere, '%s: no entry calls it' % name)
        path = HOST / defined_in
        definition = re.compile(r'^(?!static\b|extern\b)\w[\w \*]*\b%s\([^;{]*\)\s*\{' % name, re.M)
        if not (path.is_file() and definition.search(host_text[path])):
            check(False, '%s: not defined in %s' % (name, defined_in))
            continue
        prototype = None
        for body in outputs:
            match = re.search(r'^[\w][\w \*]*\b%s\([^;{}]*\);' % name, body, re.M)
            if match:
                prototype = match.group(0)
                break
        if not prototype:
            check(False, '%s: the translator emitted no prototype' % name)
            continue
        header = WORK / ('proto_%s.h' % name)
        header.write_text('#include <stdint.h>\n%s\n' % prototype)
        gcc = run('gcc', '-std=c17', '-fsigned-char', '-fsyntax-only', '-include', header, path)
        check(gcc.returncode == 0, '%s: %s disagrees with %s\n%s'
              % (name, prototype, defined_in, gcc.stderr[:600]))
        good += gcc.returncode == 0
    print('helpers: %d of %d defined and in agreement with the translator\'s prototype'
          % (good, len(helpers)))


def symbols(objects):
    listing = run('nm', '-A', '--defined-only', '-g', *objects).stdout.split('\n')
    return {line.split()[-1] for line in listing if line.strip()}


def check_twice(tree, out):
    translated, host, left = [], [], []
    for path in sorted(out.rglob('*.c')):
        if path.name == 'header_check.c':
            continue
        obj = WORK / ('t_%d.o' % len(translated))
        gcc = run('gcc', '-std=c17', '-fsigned-char', '-w', '-c', path, '-o', obj,
                  '-I', out / 'include', '-I', tree / 'src/native/dos/include')
        check(gcc.returncode == 0, '%s does not compile' % path.name)
        translated.append(obj)
    for path in sorted(HOST.rglob('*.c')):
        obj = WORK / ('h_%d.o' % len(host))
        gcc = run('gcc', '-std=c17', '-fsigned-char', '-w', '-c', path, '-o', obj,
                  '-I', HOST, '-I', HOST / 'rtl', '-I', path.parent)
        if gcc.returncode == 0:
            host.append(obj)
        else:
            left.append(str(path.relative_to(HOST)))
    both = symbols(translated) & symbols(host)
    check(both <= TWICE, 'defined twice: %s' % ', '.join(sorted(both - TWICE)))
    print('defined by a translated file and by src/native/dos: %s' % (', '.join(sorted(both)) or 'nothing'))
    if left:
        print('not looked at (need more than these include folders): %s' % ', '.join(left))


def main():
    data = config()
    check_entries(data)
    if failures:
        sys.exit(1)
    source = translator()
    print('translator copied from %s' % source)
    tree = prepare(source)
    check_refusal(tree, data)
    out = check_translation(tree, data, anew=True)
    check_helpers(out, data)
    check_twice(tree, out)
    print('%d failures' % len(failures))
    sys.exit(1 if failures else 0)


if __name__ == '__main__':
    main()
