"""Three places of the reach survey that depend on the game's files.

  python3 tests/native/lower/reach_data_check.py

The survey of tools/dune2_port_reach.py leaves
three places as they are because the files of the game never take them
outside their object. This check reads the files (binaries/game-v1.0 and,
if it is there, build/dune2/v107-files/game) and shows that:

  file.c:272      file_open reads the name of an archive member into
                  archive_name[14] until its 0: no member name is longer
                  than 13 characters;
  scenload.c:298  strstr(list of places, place)[-1]: every place of a
                  [REINFORCEMENTS] line is in the list and not at its
                  start (a place that is not found gives a null pointer);
  ini.c (v1.07)   p[-1] for the first '[' of a text: no INI file starts
                  with '['.

Rejection: an archive made here with a name of 14 characters, a place
MOON and a text that starts with '[' is refused on all three counts.
Status 77 without the game's files.

A fourth place depends on the layout of a record, not on files:
unitscr.c:721 writes the word in front of the member script, which is the
member delay. With a translation in build/port/<version> the check
compiles an assertion that the two are 2 bytes apart in the translated
records (rejection: 4 bytes apart must not compile).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
import dune2_port_lower  # noqa: E402
GAMES = [('v1.0', ROOT / 'binaries/game-v1.0'), ('v1.07', ROOT / 'build/dune2/v107-files/game')]
PLACES = '0NORTH$1EAST$2SOUTH$3WEST$4AIR$5VISIBLE$6ENEMYBASE$7HOMEBASE'
NAME_ROOM = 14


def members(data):
    """[(name, bytes)] of an archive: offsets and names up to offset 0."""
    entries, at = [], 0
    while True:
        (offset,) = struct.unpack_from('<I', data, at)
        at += 4
        if not offset:
            break
        end = data.index(b'\0', at)
        entries.append((data[at:end].decode('latin-1'), offset))
        at = end + 1
    return [(name, data[offset:entries[index + 1][1] if index + 1 < len(entries) else len(data)])
            for index, (name, offset) in enumerate(entries)]


def places(text):
    """The third word of every line of [REINFORCEMENTS], as the game
    cuts it: at the commas, in capitals."""
    found, inside = [], False
    for line in text.replace('\r', '\n').split('\n'):
        line = line.strip()
        if line.startswith('['):
            inside = line.upper().startswith('[REINFORCEMENTS]')
        elif inside and '=' in line and not line.startswith(';'):
            words = line.split('=', 1)[1].split(',')
            if len(words) >= 3:
                found.append(words[2].strip().upper())
    return found


def survey(archives):
    """(longest member name, places that are not in the list or at its
    start, INI texts that start with '[', number of INI texts)."""
    longest, wrong, bracket, texts = '', [], [], 0
    for archive, data in archives:
        for name, body in members(data):
            longest = max(longest, name, key=len)
            if not name.upper().endswith('.INI'):
                continue
            texts += 1
            if body[:1] == b'[':
                bracket.append('%s in %s' % (name, archive))
            for place in places(body.decode('latin-1')):
                if PLACES.find(place) < 1:
                    wrong.append('%s in %s of %s' % (place or '(empty)', name, archive))
    return longest, wrong, bracket, texts


def planted():
    """An archive with the three faults."""
    files = [('FOURTEEN.LETTER'[:14], b'x'), ('BAD.INI', b'[REINFORCEMENTS]\r\n1=Harkonnen,Tank,MOON,5\r\n')]
    head = sum(4 + len(name) + 1 for name, _ in files) + 4
    out, body = b'', b''
    for name, data in files:
        out += struct.pack('<I', head + len(body)) + name.encode() + b'\0'
        body += data
    return out + struct.pack('<I', 0) + body


def glide(version, apart=2):
    """unitscr.c vm_glide writes the word in front of the member script:
    that is the member delay in the translated records too. None without
    a translation of the version (tools/dune2_port_lower.py --all)."""
    include = ROOT / 'build/port' / version / 'include'
    if not (include / 'dune2_lowered.h').is_file():
        return None
    probe = include / 'glide_check.c'
    probe.write_text('#include <stddef.h>\n#include "dune2_lowered.h"\n' + ''.join(
        '_Static_assert(offsetof(struct %s, script) == offsetof(struct %s, delay) + %d'
        ' && sizeof(((struct %s *)0)->delay) == 2, "%s");\n' % (name, name, apart, name, name)
        for name in ('Object', 'Unit', 'Structure')))
    status, _output = dune2_port_lower.compile_check(probe, [include, dune2_port_lower.HOST_INCLUDE])
    probe.unlink()
    return status == 0


def main():
    failures = 0
    seen = False
    for version in ('v100', 'v107'):
        good, bad = glide(version), glide(version, 4)
        if good is None:
            print('NOT RUN %s: no build/port/%s/include/dune2_lowered.h (tools/dune2_port_lower.py --all)'
                  % (version, version))
            continue
        failures += not good or bad is not False
        print('%s %s: delay lies directly in front of script in Object, Unit and Structure as translated; '
              'rejection: 4 bytes apart %s' % ('ok  ' if good and bad is False else 'FAIL', version,
                                              'does not compile' if bad is False else 'compiles'))
    for version, folder in GAMES:
        archives = [(path.name, path.read_bytes()) for path in sorted(folder.glob('*.PAK'))]
        if not archives:
            print('%s: no archives in %s' % (version, folder))
            continue
        seen = True
        longest, wrong, bracket, texts = survey(archives)
        good = len(longest) < NAME_ROOM and not wrong and not bracket
        failures += not good
        print('%s %s: %d archives, longest member name %s (%d characters, room for %d); %d INI texts, '
              '%d places outside the list, %d texts that start with [' % (
                  'ok  ' if good else 'FAIL', version, len(archives), longest, len(longest), NAME_ROOM - 1, texts,
                  len(wrong), len(bracket)))
        for line in wrong + bracket:
            print('     ' + line)
    if not seen:
        print('NOT RUN: no game files')
        return 77
    longest, wrong, bracket, _texts = survey([('planted', planted())])
    good = len(longest) >= NAME_ROOM and len(wrong) == 1 and len(bracket) == 1
    failures += not good
    print('%s rejection: a name of %d characters, %d place outside the list, %d text that starts with ['
          % ('ok  ' if good else 'FAIL', len(longest), len(wrong), len(bracket)))
    print('%d failures' % failures)
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
