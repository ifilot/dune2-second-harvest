#!/usr/bin/env python3
"""The handwritten library of the port as a whole.

  python3 tests/native/dos/library_check.py [--types]

1. library.cmake names every C file of the packages and builds without a
   warning; no symbol is defined twice.
2. What the library needs from elsewhere is exactly what library_probe.c
   stands in for: the linker's list without the stand-ins against the
   symbols of the stand-ins. With them the program runs.
3. Every function and variable that the library defines, or that dos.h
   expects from the game, has the type that src/dune2/include declares, with
   int as int16_t and so on, and each constant of an enumeration there has the
   same value. const and the fields of records are not compared.
A second definition and a changed prototype have to be noticed.

--types prints the declaration of each name that the game has to define.
"""
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SOURCE = ROOT / 'src/native/dos'
INCLUDE = ROOT / 'src/dune2/include'
PROBE = ROOT / 'tests/native/dos/library_probe.c'
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/port-library'))
# The entry and window; input of the translator; and math.c, whose two functions
# the translator has as adaptations (adaptations.json, small-9a).
NOT_LIBRARY = ('host/', 'include/', 'replace/game/math.c')

# The build of the check: library.cmake, and the probe with every file of it.
PROJECT = '''cmake_minimum_required(VERSION 3.24)
project(library LANGUAGES C)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include("%(source)s/library.cmake")
add_executable(probe "%(probe)s")
add_executable(bare EXCLUDE_FROM_ALL "%(probe)s")
target_compile_definitions(bare PRIVATE LIBRARY_BARE)
foreach(program probe bare)
    set_target_properties(${program} PROPERTIES C_STANDARD 17 C_EXTENSIONS OFF)
    target_compile_options(${program} PRIVATE -fsigned-char -fno-strict-aliasing -Wall -Wextra)
    target_link_libraries(${program} PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,dune2_port>")
endforeach()
'''

# Records that a file of the library declares itself with other fields.
RECORDS = 'Window|Unit|Structure|Team|Script|ScriptImage'
# Places in those records that savegame.c, loadgame.c and wsaframe.c know by number.
LAYOUT = '''sizeof(Unit) == 136, sizeof(Structure) == 96, sizeof(Team) == 91, sizeof(Script) == 61, sizeof(Window) == 16,
offsetof(Script, instruction) == 0, offsetof(Script, image) == 8, offsetof(Unit, index) == 0,
offsetof(Unit, delay) == 0x10, offsetof(Unit, script) == 0x12, offsetof(Unit, frame_delay) == 0x70 + 8,
offsetof(Structure, index) == 0, offsetof(Structure, script) == 0x12, offsetof(Structure, upgrade_left) == 0x4f + 8,
offsetof(Team, index) == 0, offsetof(Team, script) == 0x1e, offsetof(ScriptImage, text) == 0,
offsetof(ScriptImage, data) == 8'''
# The headers of the host that the library uses, read before const is hidden.
SYSTEM = ('assert dirent errno fcntl limits math stdarg stdbool stddef stdint stdio stdlib string '
          'strings sys/stat sys/types time unistd').split()


def run(command, good=True, **options):
    done = subprocess.run([str(part) for part in command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          text=True, env=dict(os.environ, LC_ALL='C'), **options)
    if good and done.returncode:
        sys.exit('%s\n%s' % (' '.join(map(str, command)), done.stdout[-4000:]))
    return done.stdout


def symbols(path, option):
    """Global names of an object or library with the file of each."""
    found = []
    for line in run(['nm', '-A', '-g', option, path]).splitlines():
        where, name = line.rsplit(None, 1)
        found.append((name, where.split(':')[1]))
    return found


def commands(build):
    """The options that say how each file is read: its -I, -D and the like."""
    found = {}
    for entry in json.loads((build / 'compile_commands.json').read_text()):
        words = shlex.split(entry['command'])
        kept = [word + (' ' + words[i + 1] if word == '-isystem' else '')
                for i, word in enumerate(words) if re.match(r'-(std|D|I|isystem|f)', word)]
        found[os.path.normpath(entry['file'])] = [part for word in kept for part in word.split(' ')]
    return found


def twice(found):
    seen, double = {}, []
    for name, where in found:
        if name in seen:
            double.append('%s in %s and %s' % (name, seen[name], where))
        seen[name] = where
    return double


# ---- the prototypes

def host_types(text):
    """A header of the game with the types of the host."""
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    for pattern, to in ((r'\b(far|near|huge|interrupt|cdecl|pascal)\b', ''),
                        (r'\bunsigned\s+long(\s+int)?\b', 'uint32_t'),
                        (r'\bunsigned\s+char\b', 'uint8_t'), (r'\bsigned\s+char\b', 'int8_t'),
                        (r'\bunsigned(\s+(int|short))?\b', 'uint16_t'),
                        (r'\b(signed\s+)?long(\s+int)?\b', 'int32_t'),
                        (r'\b(short\s+int|short|int)\b', 'int16_t')):
        text = re.sub(pattern, to, text)
    return text


def constants(text):
    """The names of a file's enumerators and of its macros with a value."""
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    found = set(re.findall(r'^\s*#\s*define\s+(\w+)[ \t]+[^\s\\]', text, re.M))
    for body in re.findall(r'\benum\b[^{;()]*\{(.*?)\}', text, re.S):
        found.update(re.findall(r'(?:^|,)\s*(\w+)', body))
    return found


def write_headers(directory):
    """The converted headers, their constants renamed to GAME_x, and one file
    that includes them all, with the macros taken back so that they do not
    change the library's files. Returns the names of the constants."""
    directory.mkdir(parents=True, exist_ok=True)
    macros, order = set(), []
    texts = {path: host_types(path.read_text(encoding='latin-1')) for path in sorted(INCLUDE.glob('*.h'))}
    named = {name for text in texts.values() for body in re.findall(r'\benum\b[^{;()]*\{(.*?)\}', text, re.S)
             for name in re.findall(r'(?:^|,)\s*(\w+)', body)}
    for path, text in texts.items():
        text = re.sub(r'\b(%s)\b' % '|'.join(sorted(named)), r'GAME_\1', text)
        macros.update(re.findall(r'^\s*#\s*define\s+(\w+)', text, re.M))
        (directory / path.name).write_text(text)
        order.append(path.name)
    order.sort(key=lambda name: name != 'dune2.h')
    lines = ['#include <%s.h>' % name for name in SYSTEM] + ['#define const', '#pragma pack(push, 1)']
    lines += ['#include "%s"' % name for name in order] + ['#pragma pack(pop)']
    lines += ['#undef %s' % name for name in sorted(macros)]
    (directory / 'game_all.h').write_text('\n'.join(lines) + '\n')
    return named


def copy_sources(directory, named):
    """The library without the records that the headers declare as well, and
    with an assertion for each constant that both have. Returns their number."""
    count = 0
    shutil.rmtree(directory, ignore_errors=True)
    for path in SOURCE.rglob('*.*'):
        if path.suffix not in ('.c', '.h', '.inc'):
            continue
        to = directory / path.relative_to(SOURCE)
        to.parent.mkdir(parents=True, exist_ok=True)
        text = path.read_text()
        text = re.sub(r'^struct (%s) \{.*?\};' % RECORDS, '', text, flags=re.S | re.M)
        for name in sorted(constants(text) & named):
            text += '_Static_assert((%s) == GAME_%s, "%s");\n' % (name, name, name)
            count += 1
        to.write_text(text)
    return count


def prototypes(tree, files, options, headers, wanted):
    """The names of wanted whose type in a file is not that of the headers."""
    wrong = {}
    for name in files:
        text = run(['gcc', *[os.path.normpath(word).replace(str(SOURCE), str(tree)) if word.startswith('-I') else word
                            for word in options[str(SOURCE / name)]],
                    '-D_DEFAULT_SOURCE', '-fsyntax-only', '-fmax-errors=0', '-iquote', headers, '-include',
                    headers / 'game_all.h', tree / name], good=False)
        # savegame.c and loadgame.c name fields of their own; their assertions
        # on the sizes of the records are tested on those of the headers.
        # device.c reads the headers of the older port, with records again.
        others = [line for line in text.splitlines()
                  if line.startswith(str(tree)) and re.search(r'error: (?!conflicting types)', line)
                  and not (name.endswith(('savegame.c', 'loadgame.c')) and 'has no member named' in line)]
        assert not others, '\n'.join(others)
        for error in re.finditer(r"([^\s:]+):\d+:\d+: error: conflicting types for '(\w+)'(.*)", text):
            if error[2] in wanted:
                wrong[error[2]] = '%s: %s%s' % (name, error[2], error[3])
    return wrong


def declarations(headers):
    """Name -> header and declaration, for functions and variables."""
    found = {}
    for path in sorted(headers.glob('*.h')):
        if path.name == 'game_all.h':
            continue
        text = re.sub(r'^\s*#.*(\\\n.*)*', '', path.read_text(), flags=re.M)
        text = re.sub(r'\{[^{}]*\}', '{}', re.sub(r'\{[^{}]*\}', '{}', text))
        for statement in text.split(';'):
            statement = ' '.join(statement.split())
            if statement.startswith('typedef') or '{}' in statement:
                continue
            if '(' in statement:
                head = re.match(r'[^(]*\(\s*\*\s*(\w+)\s*\)|[^(]*?(\w+)\s*\(', statement)
                names = [head[1] or head[2]] if head else []
            elif statement.startswith('extern'):
                names = [re.match(r'.*?(\w+)\s*(\[|$)', part.strip())[1] for part in statement.split(',')]
            else:
                continue
            for name in names:
                found[name] = (path.name, statement)
    return found


def main():
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir(parents=True)

    # 1. The list of files, the build, second definitions.
    listed = re.findall(r'^\s*\$\{CMAKE_CURRENT_LIST_DIR\}/(\S+\.c)$', (SOURCE / 'library.cmake').read_text(), re.M)
    listed = [name for name in listed if not name.startswith('../')]     # of the port of v0.3.0
    present = sorted(str(path.relative_to(SOURCE)) for path in SOURCE.rglob('*.c'))
    present = [name for name in present if not name.startswith(NOT_LIBRARY)]
    assert sorted(listed) == present, 'library.cmake and the tree differ: %s' % sorted(set(listed) ^ set(present))
    build = OUT / 'cmake'
    (OUT / 'project').mkdir()
    (OUT / 'project/CMakeLists.txt').write_text(PROJECT % {'source': SOURCE, 'probe': PROBE})
    run(['cmake', '-S', OUT / 'project', '-B', build, '-DCMAKE_BUILD_TYPE=RelWithDebInfo', '-DCMAKE_C_FLAGS=-Werror'])
    run(['cmake', '--build', build, '--parallel', '4', '--target', 'dune2_port'])
    defined = symbols(build / 'libdune2_port.a', '--defined-only')
    assert not twice(defined), twice(defined)
    print('library: %d files built without a warning, %d global names, none defined twice' % (
        len(listed), len(defined)))

    # 2. What is missing, and the program with stand-ins.
    text = run(['cmake', '--build', build, '--target', 'bare'], good=False)
    missing = set(re.findall(r"undefined reference to `(\w+)'", text))
    text = run(['cmake', '--build', build, '--target', 'probe'], good=False)
    stands = {name for name, _ in symbols(build / 'CMakeFiles/probe.dir' / (str(PROBE)[1:] + '.o'),
                                          '--defined-only')} - {'main'}
    assert missing == stands, 'missing but not stood in for: %s; stood in for but not missing: %s\n%s' % (
        sorted(missing - stands), sorted(stands - missing), text[-2000:])
    print('link: %d names missing, each has its stand-in; %s' % (len(missing), run([build / 'probe']).strip()))

    # 3. The types.
    options = commands(build)
    shared = copy_sources(OUT / 'tree', write_headers(OUT / 'headers'))
    known = declarations(OUT / 'headers')
    ours = {name for name, _ in defined}
    wanted = (ours | missing) & set(known)
    if '--types' in sys.argv:
        for name in sorted(missing):
            print('  %-24s %s' % (name, '%s: %s' % known[name] if name in known else 'in no header'))
    layout = [' '.join(rule.split()) for rule in re.split(r',(?=\s*(?:sizeof|offsetof))', LAYOUT)]
    (OUT / 'layout.c').write_text(''.join('_Static_assert(%s, "%s");\n' % (rule, rule) for rule in layout))
    run(['gcc', '-fsyntax-only', '-iquote', OUT / 'headers', '-include', OUT / 'headers/game_all.h', OUT / 'layout.c'])
    wrong = prototypes(OUT / 'tree', listed, options, OUT / 'headers', wanted)
    assert not wrong, '\n'.join(wrong.values())
    print('types: %d names of the library, %d expected from outside and %d constants agree with '
          'src/dune2/include; expected but in no header: %s' % (len(ours & wanted), len(missing & wanted), shared,
                                ' '.join(sorted(missing - set(known))) or 'none'))

    print('records: %d sizes and offsets that the library has as numbers are those of the headers' % len(layout))

    # Rejections.
    (OUT / 'second.c').write_text('#include <stdint.h>\nuint16_t pointer_swap16(uint16_t v) { return v; }\n')
    run(['gcc', '-c', OUT / 'second.c', '-o', OUT / 'second.o'])
    assert twice(defined + symbols(OUT / 'second.o', '--defined-only')), 'a second definition was accepted'
    for name, right, changed in (
            ('engine/files/decode.c', 'uint16_t resource_decode4(const void *source, void *target, uint16_t limit)',
             'uint16_t resource_decode4(const void *source, void *target, uint32_t limit)'),
            ('dos.h', 'extern int16_t page_selected;', 'extern uint16_t page_selected;')):
        path = OUT / 'tree' / name
        before = path.read_text()
        assert before.count(right) == 1, name
        path.write_text(before.replace(right, changed))
        symbol = 'resource_decode4' if 'decode4' in right else 'page_selected'
        header = OUT / 'tree/engine/files/decode.h'
        kept = header.read_text()
        header.write_text(kept.replace('uint16_t limit', 'uint32_t limit') if 'decode4' in right else kept)
        found = prototypes(OUT / 'tree', ['engine/files/decode.c'], options, OUT / 'headers', wanted)
        assert symbol in found, 'a changed type of %s was accepted' % symbol
        path.write_text(before)
        header.write_text(kept)
    print('rejection: a second definition, a changed argument and a changed variable are noticed')


if __name__ == '__main__':
    main()
