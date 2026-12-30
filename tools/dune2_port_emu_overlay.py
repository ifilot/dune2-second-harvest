"""Machine of dune2_port_emu.py with the overlays of DUNE2.EXE v1.0 loaded.

  from dune2_port_emu_overlay import OverlayMachine
  m = OverlayMachine()
  ax, dx = m.call('_Fixed_To_Cardinal', 3, 500)     a function of an overlay
  m.symbol('_name')        -> where the code lies, overlay or resident
  m.stub_address('_name')  -> the entry other code calls, for far pointers
  m.overlays               the loaded overlays, by directory row
  m.where(segment, offset) -> 'row 195 +0102' and the like, for messages

  python3 tools/dune2_port_emu_overlay.py --self-test

All 36 overlays are loaded at the start and stay; nothing is ever unloaded.
For each one, what the overlay manager of Borland (VROOMM, OVRMAN) does at a
load is done once:
  - the code is copied from the FBOV part of the file to a segment here;
  - each word named by its relocation list is a selector: 8 times a row of
    the FBOV directory. It is replaced by word 0 of that row, the row's
    segment, which the MZ relocations have already moved by the load segment;
  - each 5-byte entry of its stub segment, CD 3F offset 00, becomes a far
    jump to that offset of the loaded code;
  - the word at +10h of the stub segment gets the code segment.
The manager also has a rule for selectors with bit 0 set (a function's
address taken as constants). No relocation of this program has it; the
loader refuses one.

Memory, linear addresses (the parent's layout, plus the overlays):
  10000..4C5A0  resident image, BSS and the program's stack segment
  60000..76C98  overlay code, each overlay at a paragraph (OVERLAY_SEG; the
                argument overlay_seg moves it)
  80000..8FFFF  stack of the calls
  90000         the return stub
  91000..9FFFF  alloc()
  A0000..10FFFF unused by the harness (video memory, tests' own buffers)

Not emulated: the manager itself. Code that calls it (its set-up in the
start-up code, _OvrDosHandle) finds nothing, and an overlay is always present,
so the order of loads, the overlay buffer and its discards cannot be seen.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dune2_reference  # noqa: E402
from dune2_port_emu import LOAD, Machine  # noqa: E402

OVERLAY_SEG = 0x6000            # first paragraph of the overlay code
OVERLAY_END = 0x8000            # the stack begins here
OVERLAY_HEADER = 3              # word 2 of a directory row of an overlay
STUB_HEADER = 32                # bytes of a stub segment before its entries


class Overlay:
    def __init__(self, row, stub_seg, code_seg, code_size):
        self.row = row
        self.stub_seg = stub_seg        # loaded segment of the stub entries
        self.code_seg = code_seg        # where the code is loaded
        self.code_size = code_size
        self.stubs = {}                 # code offset -> offset of its entry
        self.relocations = []           # (code offset, selector, segment)

    def __repr__(self):
        return 'Overlay(row %d, stubs %04X, code %04X, %d bytes)' % (
            self.row, self.stub_seg, self.code_seg, self.code_size)


class OverlayMachine(Machine):
    def __init__(self, exe=None, map=None, load=LOAD, overlay_seg=OVERLAY_SEG, omit=None):
        """omit = (row, index) leaves one relocation out, for the rejection
        test of the check."""
        super().__init__(exe=exe, map=map, load=load)
        data = Path(dune2_reference.reference_file(exe or dune2_reference.DEFAULT)).read_bytes()
        self.overlays = {}
        self._by_stub = {}
        self._load_overlays(data, overlay_seg, omit)

    def _load_overlays(self, data, at, omit):
        last, pages, nreloc, header = struct.unpack_from('<4H', data, 2)
        reloc_at = struct.unpack_from('<H', data, 24)[0]
        header *= 16
        end = pages * 512 - (512 - last if last else 0)
        relocated = set()
        for i in range(nreloc):
            off, seg = struct.unpack_from('<HH', data, reloc_at + 4 * i)
            relocated.add(seg * 16 + off)
        magic, _size, directory, count = struct.unpack_from('<4sIIH', data, end)
        if magic != b'FBOV':
            raise ValueError('no FBOV data behind the resident image')
        payload = end + 16
        directory -= header             # offset in the image
        rows = self.load * 16 + directory
        for row in range(count):
            word0, stub_size, kind, _group = struct.unpack('<4H', self.uc.mem_read(rows + 8 * row, 8))
            if kind != OVERLAY_HEADER:
                continue
            head = bytes(self.uc.mem_read(word0 * 16, stub_size))
            marker, _a, body, code_size, reloc_size, entries = struct.unpack_from('<HHIHHH', head)
            if marker != 0x3fcd or stub_size != STUB_HEADER + 5 * entries or reloc_size & 1:
                raise ValueError('row %d: not an overlay header' % row)
            if at * 16 + code_size > OVERLAY_END * 16:
                raise MemoryError('overlay code does not fit below the stack')
            overlay = Overlay(row, word0, at, code_size)
            code = bytearray(data[payload + body:payload + body + code_size])
            places = struct.unpack_from('<%dH' % (reloc_size // 2), data, payload + body + code_size)
            for index, place in enumerate(places):
                selector = struct.unpack_from('<H', code, place)[0]
                if selector & 7 or selector // 8 >= count:
                    raise ValueError('row %d: selector %04X is not handled' % (row, selector))
                if directory + selector not in relocated:
                    raise ValueError('row %d: directory row %d has no MZ relocation' % (row, selector // 8))
                segment = self.word(rows >> 4, (rows & 15) + selector)
                overlay.relocations.append((place, selector, segment))
                if omit != (row, index):
                    struct.pack_into('<H', code, place, segment)
            self.write(at, 0, code)
            for n in range(entries):
                entry = STUB_HEADER + 5 * n
                if head[entry:entry + 2] != b'\xcd\x3f':
                    raise ValueError('row %d: entry %d is not INT 3Fh' % (row, n))
                target = struct.unpack_from('<H', head, entry + 2)[0]
                overlay.stubs[target] = entry
                self.write(word0, entry, struct.pack('<BHH', 0xea, target, at))
            self.set_word(word0, 16, at)
            self.overlays[row] = overlay
            self._by_stub[word0] = overlay
            at += (code_size + 15) >> 4

    def symbol(self, name):
        """(loaded segment, offset). The map places a public of an overlay in
        the overlay's stub segment, at its offset in the code."""
        seg, off = super().symbol(name)
        overlay = self._by_stub.get(seg)
        return (overlay.code_seg, off) if overlay else (seg, off)

    def stub_address(self, name):
        """(segment, offset) of the stub entry of an overlay function: the
        address a far pointer to it holds in the program."""
        seg, off = super().symbol(name)
        overlay = self._by_stub[seg]
        return seg, overlay.stubs[off]

    def where(self, seg, off):
        linear = seg * 16 + off
        for o in self.overlays.values():
            if o.code_seg * 16 <= linear < o.code_seg * 16 + o.code_size:
                return 'row %d +%04X' % (o.row, linear - o.code_seg * 16)
        return '%04X:%04X (image %04X)' % (seg, off, (seg - self.load) & 0xffff)


def self_test():
    m = OverlayMachine()
    assert len(m.overlays) == 36, len(m.overlays)
    size = sum(o.code_size for o in m.overlays.values())
    ax, _ = m.call('_Fixed_To_Cardinal', 300, 512)
    assert ax == 600, ax
    print('dune2_port_emu_overlay: self-test passed, %d overlays, %d bytes, %d relocations' % (
        len(m.overlays), size, sum(len(o.relocations) for o in m.overlays.values())))


if __name__ == '__main__':
    if '--self-test' in sys.argv:
        self_test()
    else:
        print(__doc__)
