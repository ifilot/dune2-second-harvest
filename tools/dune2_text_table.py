#!/usr/bin/env python3
"""The tables of strings of Dune II v1.0, decoded from ENGLISH.PAK, and
the check of the constants that number them.

  python3 tools/dune2_text_table.py [--pak FILE] [--out-dir DIR]
      Read the archive (default binaries/game-v1.0/ENGLISH.PAK; it is
      only read), take each member that is a table of strings and
      write DIR/NAME.txt with one line "number<TAB>text" for each
      string, and DIR/text-table.json with the hash of the archive,
      the hash of every member and all strings. DIR defaults to
      build/dune2/text-table.
  python3 tools/dune2_text_table.py --check [--root TREE]
      Compare the constants of src/dune2/include/text.h and sound.h
      with their tables. Each is a line "#define NAME number", in the
      section that a comment "/* PREFIX: ..." opens:
        STR_        strings of DUNE.ENG
        INTRO_STR_  strings of INTRO.ENG
        HINT_       strings of MESSAGE.ENG
        VOC_        rows of audio_voice_files in src/dune2/sound/audio.c
        VOICE_      rows of audio_voice_messages in the same file
      A comment behind it must be the name of the sample file, or the
      sample names of the message. text.h has none: the strings are the
      game's. Every string with a word must have
      a constant, and the name must be the one the rule gives:
        1. the prefix, then the words in order, upper case and joined
           by _, as many leading words as fit in 31 characters. A
           word is a run of letters and digits; an apostrophe is
           dropped, a format (%s, %4d) is skipped. A hint that starts
           with its subject and a colon has the words of the subject
           only. A sample file gives its name without mark, %c and
           extension; a message gives the names of its samples.
        2. a name that an earlier row of the table has gets _2, _3.
        3. the names the header lists after the words "By hand:" are
           exempt from 1 and 2, but must be made of words of their
           string, in order (a row without words takes any name).
      Exit 1 on any difference.
  python3 tools/dune2_text_table.py --draft [--root TREE]
      Print the #define lines that rules 1 and 2 give, for a header to
      be written from.
  --version v107   the same for v1.07: ENGLISH.PAK of the game folder that
      tools/dune2_v107_files.py makes, text.h, sound.h, audio.c and
      textdata.c from src/dune2-v107 where that has them.

A table of strings (textcode.c, text_at) starts with one 16-bit offset
for each string, counted from the start of the table; the first offset
is therefore twice the number of strings. Each string ends with NUL.
A byte with the top bit set stands for a pair of letters (text_decode
of textcode.c; the two tables of textdata.c are repeated here and are
compared with that file). Bytes outside printing
ASCII are written as \\xNN, CR as \\r.

Every read is bounds-checked: a truncated archive, a member outside the
file, an offset outside the member or a string without its NUL is an
error. What the tool cannot show: which table the program has loaded
at a place (string.c, text_resource_load) is a property of the code,
and so is whether an argument is a text number at all.
"""
import argparse
import collections
import hashlib
import json
import pathlib
import re
import struct
import sys

import dune2_version

ROOT = pathlib.Path(__file__).resolve().parent.parent
PAK = {'v100': 'binaries/game-v1.0/ENGLISH.PAK', 'v107': 'build/dune2/v107-files/game/ENGLISH.PAK'}

FIRST = b' etainosrlhcdupm'
SECOND = (b'tasio wb' b' rnsdalm' b'h ieoras' b'nrtlc sy'
          b'nstcloer' b' dtgesio' b'nr ufmsw' b' tep.ica'
          b'e oiadur' b' laeiyod' b'eia otru' b'etoakhlr'
          b' eiu,.oa' b'nsrctlai' b'leoiratp' b'eaoip b\x80')
# v1.0 has 80h where the pair mm would be; v1.07 has the m.
LAST = {'v100': b'\x80', 'v107': b'm'}

# Members that are tables of strings: the prefix of the constants that
# number their strings (None: no constants), and whether a string that
# starts with its subject and a colon is named by the subject.
TABLES = {
    'DUNE.ENG': ('STR_', False),
    'INTRO.ENG': ('INTRO_STR_', False),
    'MESSAGE.ENG': ('HINT_', True),
    'PROTECT.ENG': (None, False),
    'TEXTA.ENG': (None, False), 'TEXTH.ENG': (None, False), 'TEXTO.ENG': (None, False),
}


class Bad(Exception):
    pass


def members(data):
    """The directory of a PAK archive: (name, offset, length) in order."""
    out = []
    at = 0
    first = None
    while True:
        if at + 4 > len(data):
            raise Bad('directory runs past the end of the archive')
        offset = struct.unpack_from('<I', data, at)[0]
        at += 4
        if offset == 0:
            break
        if offset > len(data):
            raise Bad('member offset %d outside the archive' % offset)
        end = data.find(b'\0', at, at + 13)
        if end < 0:
            raise Bad('member name without NUL at %d' % at)
        out.append([data[at:end].decode('ascii'), offset])
        at = end + 1
        first = out[0][1]
        if at >= first:
            break
    if not out:
        raise Bad('empty archive')
    if at > first:
        raise Bad('directory overlaps the first member')
    for k, entry in enumerate(out):
        nxt = out[k + 1][1] if k + 1 < len(out) else len(data)
        if nxt < entry[1]:
            raise Bad('member %s: offsets not ascending' % entry[0])
        entry.append(nxt - entry[1])
    return [tuple(e) for e in out]


def expand(packed):
    """text_decode of textcode.c."""
    out = bytearray()
    for byte in packed:
        if byte & 128:
            byte &= 127
            first = byte >> 3
            out.append(FIRST[first])
            byte = SECOND[first * 8 + (byte & 7)]
        out.append(byte)
    return bytes(out)


def show(raw):
    """Bytes as ASCII text: CR as \\r, others outside 32..126 as \\xNN."""
    out = []
    for byte in raw:
        if byte == 13:
            out.append('\\r')
        elif byte == 92:
            out.append('\\\\')
        elif 32 <= byte < 127:
            out.append(chr(byte))
        else:
            out.append('\\x%02x' % byte)
    return ''.join(out)


def strings(table, name):
    """All strings of one table, expanded."""
    if len(table) < 2:
        raise Bad('%s: no room for an offset' % name)
    first = struct.unpack_from('<H', table, 0)[0]
    if first % 2 or first == 0 or first > len(table):
        raise Bad('%s: first offset %d is not a table length' % (name, first))
    count = first // 2
    out = []
    for k in range(count):
        offset = struct.unpack_from('<H', table, 2 * k)[0]
        if offset < first or offset >= len(table):
            raise Bad('%s: offset %d of string %d outside' % (name, offset, k))
        end = table.find(b'\0', offset)
        if end < 0:
            raise Bad('%s: string %d has no NUL' % (name, k))
        out.append(expand(table[offset:end]))
    return out


def source_file(root, version, name):
    return dune2_version.find([root / f.relative_to(dune2_version.ROOT) for f in version.sources], name)


def check_codec_tables(root, version):
    """The tables above against engine/text/textdata.c."""
    path = source_file(root, version, 'engine/text/textdata.c')
    text = re.sub(r'/\*.*?\*/', '', path.read_text(), flags=re.S)
    found = {}
    for m in re.finditer(r'unsigned char (\w+)\[\d+\]\s*=\s*\{(.*?)\};', text, re.S):
        items = re.findall(r"'(.)'|(\d+)", m.group(2))
        found[m.group(1)] = bytes(ord(c) if c else int(n) for c, n in items)
    if found.get('text_first') != FIRST or found.get('text_second') != SECOND:
        raise Bad('codec tables differ from %s' % path.relative_to(root))
    return 'codec tables equal %s' % path.relative_to(root)


def load(pak):
    data = pak.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    tables = {}
    listing = []
    for name, offset, length in members(data):
        body = data[offset:offset + length]
        if len(body) != length:
            raise Bad('member %s truncated' % name)
        entry = dict(name=name, offset=offset, length=length,
                     sha256=hashlib.sha256(body).hexdigest())
        if name in TABLES:
            tables[name] = strings(body, name)
            entry['strings'] = len(tables[name])
        listing.append(entry)
    return digest, len(data), listing, tables


# --- names -----------------------------------------------------------

LIMIT = 31
SUBJECT = re.compile(r'[^:.]+:\s*\S')


def words_of(text):
    """Rule 1: the words of a string."""
    text = re.sub(r'\\r', ' ', text)
    text = re.sub(r'\\x[0-9a-f]{2}', ' ', text)
    text = re.sub(r'%[-0-9]*l?[sducx%]', ' ', text)
    text = text.replace("'", '')
    return [w.upper() for w in re.findall(r'[A-Za-z0-9]+', text)]


def leading(prefix, words):
    """Rule 1: the prefix and the leading words that fit."""
    name = prefix.rstrip('_')
    for word in words:
        if len(name) + 1 + len(word) > LIMIT:
            break
        name += '_' + word
    return name if name != prefix.rstrip('_') else None


def rule_names(prefix, rows, by_hand=()):
    """Rules 1 and 2 for a table: rows[n] is the list of words of row
    n. None for a row without words and for the numbers in by_hand,
    which do not count for rule 2."""
    out = []
    given = collections.Counter()
    for number, words in enumerate(rows):
        name = None if number in by_hand else leading(prefix, words)
        if name:
            given[name] += 1
            if given[name] > 1:
                name = '%s_%d' % (name, given[name])
        out.append(name)
    return out


def comment_of(text):
    """A string as the headers write it: CR as |, blanks squeezed."""
    return ' '.join(('"%s"' % text.replace('\\r', '|')).split())


class Group:
    """One prefix: what the comment of each number says, the words rule
    1 uses and all words of the row (for a name made by hand)."""

    def __init__(self, prefix, source, says, words, all_words=None):
        self.prefix, self.source, self.says, self.words = prefix, source, says, words
        self.all_words = all_words or words


def text_groups(tables):
    out = []
    for member, (prefix, subject) in TABLES.items():
        if prefix:
            shown = [show(raw) for raw in tables[member]]
            out.append(Group(prefix, member, [comment_of(s) for s in shown],
                             [words_of(s.split(':')[0] if subject and SUBJECT.match(s) else s) for s in shown],
                             [words_of(s) for s in shown]))
    return out


def initializer(text, name):
    m = re.search(r'\b%s\[\w*\]\s*=\s*\{(.*?)\n\};' % name, text, re.S)
    if not m:
        raise Bad('audio.c: no table %s' % name)
    return re.sub(r'/\*.*?\*/', '', m.group(1), flags=re.S)


def voice_groups(audio, header):
    """The sample files and the messages of audio.c. A message row may
    name its samples by number or by the VOC_ constants of the header."""
    text = audio.read_text()
    files = re.findall(r'\{\s*"([^"]*)"\s*,', initializer(text, 'audio_voice_files'))
    stems = [re.sub(r'^[-+/?]', '', f).replace('%c', '').rsplit('.', 1)[0].upper() for f in files]
    value = {name: number for name, number, said in constants(header, 'VOC_')[0]} if header.is_file() else {}
    rows = []
    for row in re.findall(r'\{\s*\{([^}]*)\}', initializer(text, 'audio_voice_messages')):
        numbers = [value[x] if x in value else int(x) for x in (y.strip() for y in row.split(','))]
        if any(n < -1 or n >= len(files) for n in numbers):
            raise Bad('audio.c: a message names a sample outside the table')
        rows.append([stems[n] for n in numbers if n != -1])
    return [Group('VOC_', 'audio_voice_files', ['"%s"' % f for f in files], [[s] for s in stems]),
            Group('VOICE_', 'audio_voice_messages', ['"%s"' % ' '.join(w) for w in rows], rows)]


DEFINE = re.compile(r'^#define\s+(\w+)\s+(\d+)\s*(/\*.*)?$')
SECTION = re.compile(r'^/\* ([A-Z_]+_): ')


def constants(path, prefix):
    """(name, number, comment text) of each #define with the prefix in
    the section of the header that a comment "/* PREFIX: ..." opens
    (the next such comment ends it), and the names the header lists
    as made by hand."""
    text = path.read_text()
    by_hand = set()
    for m in re.finditer(r'By hand:(.*?)\*/', text, re.S):
        by_hand |= set(re.findall(r'\b[A-Z][A-Z0-9_]+\b', m.group(1)))
    lines = text.split('\n')
    out = []
    inside = False
    k = 0
    while k < len(lines):
        section = SECTION.match(lines[k])
        if section:
            inside = section.group(1) == prefix
        m = DEFINE.match(lines[k])
        k += 1
        if not inside or not m or not m.group(1).startswith(prefix):
            continue
        comment = m.group(3) or ''
        if not comment and k < len(lines) and lines[k].lstrip().startswith('/*'):
            comment = lines[k].strip()
            k += 1
        while comment and '*/' not in comment and k < len(lines):
            comment += ' ' + re.sub(r'^\*\s?(?!/)', '', lines[k].strip())
            k += 1
        said = ' '.join(comment.replace('/*', '', 1).rsplit('*/', 1)[0].split())
        out.append((m.group(1), int(m.group(2)), said))
    return out, by_hand


def subsequence(part, whole):
    it = iter(whole)
    return all(word in it for word in part)


def compare(header, group):
    """The constants of one group against its table."""
    found, by_hand = constants(header, group.prefix)
    rule = rule_names(group.prefix, group.words, {number for name, number, said in found if name in by_hand})
    bad = []
    seen = {}
    names = set()
    for name, number, said in found:
        if number >= len(group.says):
            bad.append('%s: %s has no number %d' % (name, group.source, number))
            continue
        if said and said != group.says[number]:
            bad.append('%s = %d: the header says %s, %s has %s' % (name, number, said, group.source, group.says[number]))
        if number in seen:
            bad.append('%s and %s have the number %d' % (name, seen[number], number))
        if name in names:
            bad.append('%s is defined twice' % name)
        if len(name) > LIMIT:
            bad.append('%s is longer than %d characters' % (name, LIMIT))
        seen[number] = name
        names.add(name)
        if name in by_hand:
            mine = name[len(group.prefix):].split('_')
            if group.all_words[number] and not subsequence(mine, group.all_words[number]):
                bad.append('%s = %d: made by hand, but not of the words %s' % (
                    name, number, ' '.join(group.all_words[number])))
        elif rule[number] != name:
            bad.append('%s = %d: the rule gives %s' % (name, number, rule[number]))
    for number, words in enumerate(group.all_words):
        if words and number not in seen:
            bad.append('%s: number %d, %s, has no constant' % (group.source, number, group.says[number]))
    return len(found), bad


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--pak', type=pathlib.Path)
    parser.add_argument('--root', type=pathlib.Path, default=ROOT)
    parser.add_argument('--out-dir', type=pathlib.Path)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--draft', action='store_true')
    dune2_version.argument(parser)
    args = parser.parse_args()
    version = dune2_version.get(args.version)
    pak = args.pak or args.root / PAK[version.key]
    global SECOND
    SECOND = SECOND[:-1] + LAST[version.key]
    try:
        note = check_codec_tables(args.root, version)
        digest, size, listing, tables = load(pak)
        if args.check or args.draft:
            text, sound, audio = (source_file(args.root, version, n) for n in ('include/text.h', 'include/sound.h', 'sound/audio.c'))
            groups = [(text, g) for g in text_groups(tables)] + [(sound, g) for g in voice_groups(audio, sound)]
    except (Bad, OSError) as error:
        print('ERROR: %s' % error)
        return 2
    print('%s: %d bytes, sha256 %s' % (pak.name, size, digest))
    print(note)
    if args.draft:
        for header, group in groups:
            print('\n/* %s of %s */' % (group.prefix, group.source))
            for number, name in enumerate(rule_names(group.prefix, group.words)):
                if name:
                    print('#define %s %d /* %s */' % (name, number, group.says[number]))
        return 0
    if args.check:
        failed = False
        for header, group in groups:
            count, bad = compare(header, group)
            for line in bad:
                print('  ' + line)
            print('%-11s %-22s %3d rows, %3d constants in %s, %d differences' % (
                group.prefix, group.source, len(group.says), count, header.name, len(bad)))
            failed |= bool(bad)
        print('DIFFERENT' if failed else 'EQUAL: every constant has the number, the words and the name of its row')
        return 1 if failed else 0
    out = args.out_dir or args.root / 'build/dune2/text-table'
    out.mkdir(parents=True, exist_ok=True)
    for name, rows in tables.items():
        lines = ['%d\t%s' % (k, show(raw)) for k, raw in enumerate(rows)]
        (out / (name + '.txt')).write_text('\n'.join(lines) + '\n')
        print('%-12s %4d strings -> %s' % (name, len(rows), out / (name + '.txt')))
    record = dict(format='dune2-text-table-v1', input=pak.name, bytes=size, sha256=digest,
                  members=listing, tables={n: [show(r) for r in rows] for n, rows in tables.items()})
    (out / 'text-table.json').write_text(json.dumps(record, indent=1) + '\n')
    print('written: %s' % (out / 'text-table.json'))
    return 0


if __name__ == '__main__':
    sys.exit(main())
