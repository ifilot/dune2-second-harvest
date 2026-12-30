#!/usr/bin/env python3
"""The patches between the archives of Dune II v1.0 and v1.07, one each way.

  python3 tools/dune2_store_patch.py make OLD-FOLDER NEW-FOLDER PATCH
      writes the patch from the folders of the two versions
      (src/native/patches/v100-v107.bin; v107-v100.bin with them exchanged)
  python3 tools/dune2_store_patch.py apply PATCH OLD-FOLDER OUT-FOLDER
      what the launcher does (src/native/app/store.c)
  python3 tools/dune2_store_patch.py report PATCH OLD-FOLDER NEW-FOLDER
      which members the bytes of the patch belong to
  python3 tools/dune2_store_patch.py c PATCH OUT.inc
      the bytes as numbers, for an array of C (src/native/app/patches.c)

The patch knows its files by name, size and SHA-256 at both ends, so it can
join any two sets of files. It holds, all numbers little-endian:

  "D2SP" 1  old files: count, then name (13 bytes, zeros behind), size (4),
            SHA-256 (32) of each; new files in the same way
  commands, for the new files behind each other, a byte and its numbers
  (7 bits a byte, low ones first, high bit: more follow; signed ones doubled,
  plus one and negated when below zero):
    0            the end
    1 N BYTES    N bytes as they are
    2 N D        N bytes from place P + D
    3 N D A      N numbers of 32 bits from place P + D, A added to each
  Places count through the old files, behind each other, and on into the new
  ones made so far. P is where the last command 2 or 3 stopped reading, at
  first 0; a command 1 moves P on by its length.

Command 3 is for the tables of offsets in the animations: most of the changed
ones are the same pictures in a file two bytes longer.
"""
import argparse
import hashlib
import struct
import sys
from array import array
from pathlib import Path

ARCHIVES = ('DUNE.PAK', 'ENGLISH.PAK', 'FINALE.PAK', 'INTRO.PAK', 'MENTAT.PAK', 'SCENARIO.PAK')
MAGIC = b'D2SP\x01'
END, BYTES, COPY, ADD = range(4)


def number(value):
    out = bytearray()
    while value > 127:
        out.append(value & 127 | 128)
        value >>= 7
    return bytes(out) + bytes([value])


def signed(value):
    return number(value * 2 if value >= 0 else -value * 2 - 1)


def common(data, a, b, end):
    """How far data[a:] and data[b:end] agree."""
    n, step = 0, 64
    while b + n < end:
        k = min(step, end - b - n)
        if data[a + n:a + n + k] == data[b + n:b + n + k]:
            n += k
            step = min(step * 2, 1 << 16)
        elif k == 1:
            break
        else:
            step = max(k // 2, 1)
    return n


def words(data, a, b, end):
    """(count, difference) of the run of 32-bit numbers at b that are those
    at a plus one difference."""
    if b + 8 > end or a < 0 or a + 8 > b:
        return 0, 0
    get = struct.Struct('<I').unpack_from
    add = (get(data, b)[0] - get(data, a)[0]) & 0xffffffff
    add = add - (1 << 32) if add >> 31 else add
    n = 0
    while b + 4 * n + 4 <= end and a + 4 * n + 4 <= b and \
            (get(data, a + 4 * n)[0] + add) & 0xffffffff == get(data, b + 4 * n)[0]:
        n += 1
    return n, add


def chains(data, size):
    """For each place the one before it that begins with the same bytes."""
    before, last = array('i', [-1]) * len(data), {}
    for i in range(len(data) - size + 1):
        key = data[i:i + size]
        before[i] = last.get(key, -1)
        last[key] = i
    return before


# Of the earlier places that begin alike, how many are tried for each length.
DEPTH = 64


def commands(old, new):
    """Yields (kind, place in new, count, place read, added)."""
    data, start = old + new, len(old)
    at, end, place, literal = start, len(data), 0, start
    alike = [chains(data, size) for size in (16, 8, 5, 4)]

    def candidates(position, expected):
        yield expected
        for size in (12, 7, 5, 4, 3):
            key = data[position:position + size]
            found = data.find(key, max(0, expected - 4096), max(0, min(position + size - 1, expected + 4096)))
            if found >= 0:
                yield found
        for before in alike:
            found, tries = before[position], DEPTH
            while found >= 0 and tries:
                yield found
                found, tries = before[found], tries - 1

    def best_at(at):
        """(gain, kind, count, place read, added, length) of the command that
        saves the most bytes at this place, or None."""
        expected = place + at - literal
        best = None
        for shift in (0, -2, 2, -4, 4):
            n, add = words(data, expected + shift, at, end)
            if n >= 3 and add:
                cost = 1 + len(number(n)) + len(signed(shift)) + len(signed(add))
                best = (4 * n - cost, ADD, n, expected + shift, add, 4 * n)
                break
        for where in candidates(at, expected):
            if not 0 <= where < at:
                continue
            n = common(data, where, at, end)
            cost = 1 + len(number(n)) + len(signed(where - expected))
            gain = n - cost - (2 if literal == at else 3)
            if n and (best is None or gain > best[0]):
                best = (gain, COPY, n, where, 0, n)
        return best

    # A copy is taken when it makes the patch one byte longer at the most: it
    # saves a literal then, or begins a run of copies that does. The patch is
    # the smallest so; shorter copies would only write the same bytes of the
    # game in another way.
    later = None
    while at < end:
        best, later = later or best_at(at), None
        if best is None or best[0] < -1:
            at += 1
            continue
        if best[1] == COPY and best[5] < 64 and at + 1 < end:
            next_one = best_at(at + 1)
            if next_one and next_one[0] > best[0] + 1:
                at, later = at + 1, next_one
                continue
        if literal < at:
            yield BYTES, literal - start, at - literal, 0, 0
        _, kind, n, where, add, length = best
        yield kind, at - start, n, where, add
        at += length
        place = where + length
        literal = at
    if literal < at:
        yield BYTES, literal - start, at - literal, 0, 0


def describe(folder, names):
    out, blob = bytes([len(names)]), b''
    for name in names:
        data = (Path(folder) / name).read_bytes()
        out += name.encode().ljust(13, b'\0') + struct.pack('<I', len(data)) + hashlib.sha256(data).digest()
        blob += data
    return out, blob


def make(old_folder, new_folder, names=ARCHIVES):
    head, old = describe(old_folder, names)
    tail, new = describe(new_folder, names)
    out, place = bytearray(MAGIC + head + tail), 0
    for kind, at, n, where, add in commands(old, new):
        out += bytes([kind]) + number(n)
        if kind == BYTES:
            out += new[at:at + n]
            place += n
            continue
        out += signed(where - place)
        if kind == ADD:
            out += signed(add)
        place = where + (4 * n if kind == ADD else n)
    return bytes(out + bytes([END]))


class Reader:
    def __init__(self, data):
        self.data, self.at = data, 0

    def take(self, n):
        part = self.data[self.at:self.at + n]
        if len(part) != n:
            raise ValueError('the patch ends too early')
        self.at += n
        return part

    def number(self):
        value = shift = 0
        while True:
            byte = self.take(1)[0]
            value |= (byte & 127) << shift
            shift += 7
            if byte < 128:
                return value

    def signed(self):
        value = self.number()
        return -(value + 1) // 2 if value & 1 else value // 2

    def files(self):
        out = []
        for _ in range(self.take(1)[0]):
            name = self.take(13).rstrip(b'\0').decode()
            out.append((name, struct.unpack('<I', self.take(4))[0], self.take(32)))
        return out


def decode(patch, old_files):
    """({name: bytes} of the new files, [(kind, place in the new files, bytes of it)])."""
    reader = Reader(patch)
    if reader.take(5) != MAGIC:
        raise ValueError('not a patch')
    data = bytearray()
    for name, size, digest in reader.files():
        part = old_files.get(name, b'')
        if len(part) != size or hashlib.sha256(part).digest() != digest:
            raise ValueError('%s is not the file that the patch is for' % name)
        data += part
    wanted, start, place, trace = reader.files(), len(data), 0, []
    while (kind := reader.take(1)[0]) != END:
        n, at = reader.number(), len(data)
        if kind == BYTES:
            data += reader.take(n)
            place += n
        elif kind in (COPY, ADD):
            place += reader.signed()
            length = 4 * n if kind == ADD else n
            add = reader.signed() if kind == ADD else 0
            if place < 0 or place >= len(data):
                raise ValueError('a place outside the files')
            if kind == ADD:
                for i in range(n):
                    value = struct.unpack_from('<I', data, place + 4 * i)[0]
                    data += struct.pack('<I', (value + add) & 0xffffffff)
            else:
                for i in range(0, n, max(1, at - place)):
                    data += data[place + i:place + min(i + at - place, n)]
            place += length
        else:
            raise ValueError('unknown command %d' % kind)
        trace.append((kind, at - start, len(data) - at))
    out, at = {}, start
    for name, size, digest in wanted:
        part = bytes(data[at:at + size])
        if hashlib.sha256(part).digest() != digest:
            raise ValueError('%s does not come out as it has to' % name)
        out[name] = part
        at += size
    if at != len(data):
        raise ValueError('the patch makes more than the files')
    return out, trace


def members(archive):
    """[(name, first, end)] of a PAK."""
    out, at = [], 0
    while (offset := struct.unpack_from('<I', archive, at)[0]) != 0:
        stop = archive.index(b'\0', at + 4)
        out.append([archive[at + 4:stop].decode(), offset, len(archive)])
        at = stop + 1
        if len(out) > 1:
            out[-2][2] = offset
        if at >= out[0][1]:
            break
    return out


def report(patch, old_folder, new_folder):
    old = {name: (Path(old_folder) / name).read_bytes() for name in ARCHIVES}
    new, trace = decode(patch, old)
    known = {}
    for name in ARCHIVES:
        for member, first, end in members(old[name]):
            known[member] = (name, old[name][first:end])
    literal, spans, base = {}, [], 0
    for name in new:
        listed = members(new[name])
        spans.append((base, base + listed[0][1], name, '(table of contents)', b''))
        spans += [(base + a, base + b, name, m, new[name][a:b]) for m, a, b in listed]
        base += len(new[name])
    for kind, at, n in trace:
        if kind == BYTES:
            for first, end, name, member, _ in spans:
                k = min(end, at + n) - max(first, at)
                if k > 0:
                    literal[name, member] = literal.get((name, member), 0) + k
    changed = 0
    print('%-13s %-20s %8s %8s  %s' % ('archive', 'member', 'size', 'literal', 'in v1.0'))
    for first, end, name, member, data in spans:
        before = known.get(member)
        state = '' if member.startswith('(') else 'new' if before is None else \
            ('the same' if before[1] == data else 'changed, %d bytes' % len(before[1])) + \
            ('' if before[0] == name else ', in ' + before[0])
        if literal.get((name, member)) or state not in ('', 'the same'):
            changed += 1
            print('%-13s %-20s %8d %8d  %s' % (name, member, end - first, literal.get((name, member), 0), state))
    print('%d rows; %d literal bytes of %d in the patch; the files have %d' % (
        changed, sum(literal.values()), len(patch), base))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('what', choices=('make', 'apply', 'report', 'c'))
    parser.add_argument('names', nargs='+')
    args = parser.parse_args()
    a = args.names
    if args.what == 'make':
        patch = make(a[0], a[1])
        decode(patch, {n: (Path(a[0]) / n).read_bytes() for n in ARCHIVES})
        Path(a[2]).write_bytes(patch)
        print('%s: %d bytes, SHA-256 %s' % (a[2], len(patch), hashlib.sha256(patch).hexdigest()))
    elif args.what == 'apply':
        new, _ = decode(Path(a[0]).read_bytes(), {n: (Path(a[1]) / n).read_bytes() for n in ARCHIVES})
        for name, data in new.items():
            (Path(a[2]) / name).write_bytes(data)
    elif args.what == 'report':
        report(Path(a[0]).read_bytes(), a[1], a[2])
    else:
        data = Path(a[0]).read_bytes()
        rows = [','.join(map(str, data[i:i + 32])) for i in range(0, len(data), 32)]
        Path(a[1]).write_text(',\n'.join(rows) + '\n')


if __name__ == '__main__':
    sys.exit(main())
