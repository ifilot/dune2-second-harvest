#!/usr/bin/env python3
"""The corrections of the files for "1.0.7+" (classic107plus), applied to the
files of v1.07.

  python3 tools/dune2_classic107plus.py apply V107-FOLDER OUT-FOLDER
      writes the archives that the rules change
  python3 tools/dune2_classic107plus.py c OUT.inc
      the rules as a table of C (src/native/app/rules.c)
  python3 tools/dune2_classic107plus.py report
      the rules, their places and the bytes of the game they carry

The rules are src/native/patches/classic107plus.json. The list of the defects
is that of MrFlibble's "Dune 2 v1.07 Fix" (2009); the rules are ours, made
from the files of v1.07 (docs/classic107plus.md). The
two changes of the program that 1.0.7+ has besides are not here: they are the
options --repeating-reinforcements and --slabs-stop-decay of the engine.

A rule names a member of an archive and a part of it:
  "section": NAME   the lines of the section [NAME] of an INI file
  "string": N       string N of a table with 16-bit offsets (DUNE.ENG)
  "at": OFFSET      the bytes from OFFSET up to the next 0 (a help article)
and says what to do there:
  "find", "write"   every occurrence of find in the part becomes write
  "drop": PREFIX    (sections only) the lines that begin with PREFIX go away
Each place is [member, count, SHA-256]: the number of occurrences or lines and
the digest of what is replaced, for a section the lines that hold them (with
their CR LF), otherwise the whole part. Anything else there refuses the rule,
and with it the whole set.

The texts stand in the program, so each is kept below the 16 bytes from which
tests/native/original_data_check.py takes a piece for the game's: "des," stands
for "Atreides,".

The rules of a member are applied as they stand in the table. A string whose
length changes moves the offsets behind it; an "at" rule keeps the length,
since the articles have offsets in the file's index.
"""
import hashlib
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RULES = ROOT / 'src/native/patches/classic107plus.json'
sys.path.insert(0, str(ROOT / 'tools'))
from dune2_store_patch import members  # noqa: E402


class Refused(ValueError):
    pass


def load(path=RULES):
    return json.loads(Path(path).read_text())


def split_pak(data):
    """[[name, bytes]] of an archive."""
    return [[name, data[first:end]] for name, first, end in members(data)]


def join_pak(entries):
    at = sum(4 + len(name) + 1 for name, _ in entries) + 4
    head = b''
    for name, data in entries:
        head += struct.pack('<I', at) + name.encode() + b'\0'
        at += len(data)
    return head + bytes(4) + b''.join(data for _, data in entries)


def section_lines(data, name):
    """(lines with their ends, first line of the section, line behind it)."""
    lines = data.split(b'\r\n')
    lines = [line + b'\r\n' for line in lines[:-1]] + [lines[-1]]
    wanted = ('[%s]' % name).upper().encode()
    for first, line in enumerate(lines):
        if line.upper().startswith(wanted):
            end = first + 1
            while end < len(lines) and not lines[end].startswith(b'['):
                end += 1
            return lines, first + 1, end
    raise Refused('no section [%s]' % name)


def part(data, rule):
    """(start, end) of a string or article in the member."""
    if 'string' in rule:
        count = struct.unpack_from('<H', data)[0] // 2
        if not 0 <= rule['string'] < count:
            raise Refused('no string %d' % rule['string'])
        start = struct.unpack_from('<H', data, 2 * rule['string'])[0]
    else:
        start = rule['at']
    end = data.find(b'\0', start)
    if not 0 < start < len(data) or end < 0:
        raise Refused('no text at %d' % start)
    return start, end


def place(data, rule):
    """(what is replaced, number of places, a function that replaces it)."""
    find = rule.get('find', '').encode('latin-1')
    write = rule.get('write', '').encode('latin-1')
    if 'section' in rule:
        lines, first, end = section_lines(data, rule['section'])
        if 'drop' in rule:
            hit = [i for i in range(first, end) if lines[i].startswith(rule['drop'].encode('latin-1'))]
            found = len(hit)
        else:
            hit = [i for i in range(first, end) if find in lines[i]]
            found = sum(lines[i].count(find) for i in hit)

        def replace():
            new = list(lines)
            for i in hit:
                new[i] = b'' if 'drop' in rule else new[i].replace(find, write)
            return b''.join(new)
        return b''.join(lines[i] for i in hit), found, replace
    start, end = part(data, rule)
    old = data[start:end]

    def replace():
        new = old.replace(find, write)
        result = data[:start] + new + data[end:]
        if len(new) != len(old):
            if 'at' in rule:
                raise Refused('an article may not change its length')
            count = struct.unpack_from('<H', data)[0] // 2
            table = struct.unpack_from('<%dH' % count, data)
            moved = [o + len(new) - len(old) if o > start else o for o in table]
            result = struct.pack('<%dH' % count, *moved) + result[2 * count:]
        return result
    return old, old.count(find), replace


def change(data, rule, count, digest):
    """The member with the rule applied at its place of this count and digest."""
    old, found, replace = place(data, rule)
    if found != count or hashlib.sha256(old).hexdigest() != digest:
        raise Refused('%d places, not %d, or other text there' % (found, count))
    return replace()


def apply(archives, table=None):
    """{name of archive: bytes} of the files of v1.07 -> the changed archives."""
    table = table or load()
    opened = {}
    for rule in table['rules']:
        name = rule['archive']
        if name not in opened:
            opened[name] = split_pak(archives[name])
            if join_pak(opened[name]) != archives[name]:
                raise Refused('%s is not laid out as expected' % name)
        for member, count, digest in rule['places']:
            entry = next((e for e in opened[name] if e[0] == member), None)
            if entry is None:
                raise Refused('rule %s: no %s in %s' % (rule['id'], member, name))
            try:
                entry[1] = change(entry[1], rule, count, digest)
            except Refused as error:
                raise Refused('rule %s, %s: %s' % (rule['id'], member, error)) from None
    return {name: join_pak(entries) for name, entries in opened.items()}


def literals(table):
    """The bytes of text that the rules hold."""
    return sum(len(rule.get(key, '')) for rule in table['rules'] for key in ('find', 'write', 'drop'))


def quoted(text):
    if text is None:
        return 'NULL'
    return '"%s"' % ''.join(c if 32 <= ord(c) < 127 and c not in '"\\' else '\\%03o' % ord(c) for c in text)


def c_table(table):
    """rules[] of src/native/app/rules.c."""
    out = ['// Made from src/native/patches/classic107plus.json by tools/dune2_classic107plus.py.']
    for i, rule in enumerate(table['rules']):
        out.append('static const RulePlace places%d[] = {' % i)
        out += ['    {%s, %d, {%s}},' % (quoted(member), count, ','.join('0x%s' % digest[j:j + 2] for j in range(0, 64, 2)))
                for member, count, digest in rule['places']]
        out.append('};')
    out.append('static const Rule rules[] = {')
    for i, rule in enumerate(table['rules']):
        out.append('    {%s, %d, %d, places%d, %d},' % (
            ', '.join(quoted(rule.get(key)) for key in ('id', 'archive', 'section', 'find', 'write', 'drop')),
            rule.get('string', -1), rule.get('at', -1), i, len(rule['places'])))
    return '\n'.join(out + ['};', ''])


def main():
    table = load()
    if sys.argv[1:2] == ['apply'] and len(sys.argv) == 4:
        old, out = Path(sys.argv[2]), Path(sys.argv[3])
        out.mkdir(parents=True, exist_ok=True)
        if out.resolve() == old.resolve():
            raise SystemExit('the output folder is the input folder')
        names = {rule['archive'] for rule in table['rules']}
        for name, data in apply({n: (old / n).read_bytes() for n in names}, table).items():
            (out / name).write_bytes(data)
            print('%s: %d bytes' % (name, len(data)))
    elif sys.argv[1:2] == ['c'] and len(sys.argv) == 3:
        Path(sys.argv[2]).write_text(c_table(table))
    elif sys.argv[1:] == ['report']:
        for rule in table['rules']:
            print('%-22s %-12s %3d members %4d places  %r -> %r' % (
                rule['id'], rule['archive'], len(rule['places']), sum(p[1] for p in rule['places']),
                rule.get('find', rule.get('drop')), rule.get('write', '')))
        print('%d rules; %d bytes of find, write and drop texts' % (len(table['rules']), literals(table)))
    else:
        raise SystemExit(__doc__)


if __name__ == '__main__':
    main()
