"""The two sides of function_diff.py: the original machine code under
OverlayMachine and the translated C in a host shared object, with one way to
read the state of both.

A value is compared in the DOS layout. Pointer fields are replaced by zeros and
listed with what they point at:
  None                     the null pointer
  ('region', name, n, o)   byte o (DOS layout) of element n of a named block
  ('sym', name, o)         byte o of a global variable
  ('func', name)           a function
  ('str', bytes)           a constant string
  ('abs', linear)          the same address in conventional memory
"""
import bisect
import ctypes
import ctypes.util
import json
import mmap
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(HERE))
from dune2_port_emu_overlay import OverlayMachine  # noqa: E402

V107 = os.environ.get('DIFF_VERSION') == 'v107'
WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / ('build/dune2/port-diff' + ('-v107' if V107 else ''))))
# -fpatchable-function-entry: 16 bytes of NOP at each entry, where a stub is
# planted. No inlining, so that every call reaches it.
FLAGS = '-fno-inline -fno-ipa-cp -fno-ipa-sra -fno-ipa-icf -fpatchable-function-entry=16'
TIME = ('clock_ticks', 'recording_ticks')   # the host's timer counts them by itself
STOP = 0x60                             # interrupt of the DOS stubs


def run(*command, **options):
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True, errors='replace', **options)
    if done.returncode:
        raise RuntimeError('%s\n%s' % (' '.join(map(str, command)), (done.stdout + done.stderr)[-4000:]))
    return done.stdout


# ---- building ---------------------------------------------------------------

def build(mutate=None):
    """Translate the game, link it with the library into game.so and write the
    types. mutate(tree) may change the translation before it is compiled.
    Returns (shared object, types, translation folder)."""
    import adaptations_check as adaptations
    adaptations.WORK = WORK / 'translation'
    if V107:
        import v107_tree
        tree = v107_tree.prepare(adaptations.translator())
        status, _total, text = v107_tree.translate(tree)
    else:
        tree = adaptations.prepare(adaptations.translator())
        adaptations.check_translation(tree, adaptations.config())
        status, text = len(adaptations.failures), '\n'.join(map(str, adaptations.failures))
    if status:
        raise RuntimeError('the translation is not good\n' + text[-4000:])
    out = tree / 'build/port/v100'
    if mutate:
        mutate(out)
    build_dir = WORK / 'cm'
    shutil.rmtree(build_dir, ignore_errors=True)
    run('cmake', '-S', ROOT / 'src/native/dos', '-B', build_dir, '-G', 'Ninja', '-DWINDOW=OFF',
        '-DCMAKE_POSITION_INDEPENDENT_CODE=ON', '-DDUNE2_V107=' + ('ON' if V107 else 'OFF'), '-DCMAKE_BUILD_TYPE=RelWithDebInfo', '-DCMAKE_C_FLAGS=' + FLAGS,
        '-DDUNE2_TRANSLATED=%s' % out, '-DDUNE2_LOWER_INCLUDE=%s' % (tree / 'src/native/dos/include'))
    shared = compile_and_link(WORK / 'game.so')
    return shared, types_of(shared), out


def machine():
    """The original under the emulator, with its overlays: v1.0, or v1.07."""
    if not V107:
        return OverlayMachine()
    import dune2_port_emu_v107 as v107
    import dune2_reference
    path = v107.VERSION.reference_path()
    saved = dune2_reference.reference_file, dune2_reference.ORIGINAL
    # as dune2_port_emu_v107.Machine does, here around the loading of the overlays too
    dune2_reference.reference_file, dune2_reference.ORIGINAL = lambda given: given, v107.VERSION.pin
    try:
        return OverlayMachine(path, v107.MAP)
    finally:
        dune2_reference.reference_file, dune2_reference.ORIGINAL = saved


def compile_and_link(shared):
    """Compile what has changed of the translation and link the shared object."""
    build_dir = WORK / 'cm'
    run('cmake', '--build', build_dir, '--target', 'dune2')
    objects = sorted(build_dir.glob('CMakeFiles/dune2_translated.dir/**/*.o')) + \
        sorted(build_dir.glob('CMakeFiles/dos_host.dir/**/*.o'))
    link = ['gcc', '-shared', '-o', shared, '-Wl,-Bsymbolic', '-Wl,--no-undefined', *objects,
            '-Wl,--whole-archive', build_dir / 'libdune2_port.a', '-Wl,--no-whole-archive', '-lpthread', '-lm']
    if 'sound/device.c' in (build_dir / 'build.ninja').read_text():
        link.append('-lopenal')
    run(*link)
    return shared


def no_core():
    """In a child that may fault: PR_SET_DUMPABLE 0, no core file."""
    ctypes.CDLL(None).prctl(4, 0)


def nm(shared):
    """name -> (address, size, class) of the defined symbols with a size."""
    found = {}
    for line in run('nm', '-S', '--defined-only', shared).splitlines():
        parts = line.split()
        if len(parts) == 4:
            address, size, kind, name = parts
            if name not in found or kind.isupper():
                found[name] = (int(address, 16), int(size, 16), kind)
    return found


def types_of(shared):
    (WORK / 'names.json').write_text(json.dumps(sorted(nm(shared))))
    environment = dict(os.environ, DIFF_SO=str(shared), DIFF_NAMES=str(WORK / 'names.json'),
                       DIFF_OUT=str(WORK / 'types.json'))
    environment.pop('PYTHONPATH', None)
    run('gdb', '-batch', '-nx', '-x', HERE / 'function_diff_types.py', env=environment)
    return json.loads((WORK / 'types.json').read_text())


# ---- types ------------------------------------------------------------------

class Types:
    def __init__(self, data):
        self.records = data['records']
        self.named = {}
        self._size, self._pointer = {}, {}
        self._keys, self._leaves = {}, {}

    def key(self, t):
        kept = self._keys.get(id(t))        # with t itself, so that no other gets its id
        if kept is None:
            kept = self._keys[id(t)] = json.dumps(t), t
        return kept[0]

    def host_size(self, t):
        kind = t[0]
        if kind == 'i' or kind == 'f':
            return t[1]
        if kind == 'p':
            return 8
        if kind == 'a':
            return t[1] * self.host_size(t[2])
        if kind == 'r':
            return self.records[t[1]][1]
        raise ValueError('no size: %r' % t)

    def dos_size(self, t):
        key = self.key(t)
        if key not in self._size:
            kind = t[0]
            if kind == 'p':
                size = 4
            elif kind == 'a':
                size = t[1] * self.dos_size(t[2])
            elif kind == 'r':
                record, host, fields = self.records[t[1]]
                if not self.has_pointer(t):
                    size = host
                elif record == 'u':
                    size = max(self.dos_size(f[2]) for f in fields)
                else:
                    size = host - sum(self.host_size(f[2]) - self.dos_size(f[2]) for f in fields if not f[3])
            else:
                size = self.host_size(t)
            self._size[key] = size
        return self._size[key]

    def has_pointer(self, t):
        key = self.key(t)
        if key not in self._pointer:
            kind = t[0]
            if kind == 'p':
                value = True
            elif kind == 'a':
                value = self.has_pointer(t[2])
            elif kind == 'r':
                self._pointer[key] = False      # a record that names itself
                value = any(self.has_pointer(f[2]) for f in self.records[t[1]][2])
            else:
                value = False
            self._pointer[key] = value
        return self._pointer[key]

    def leaves(self, t):
        key = self.key(t)
        if key not in self._leaves:
            self._leaves[key] = tuple(self._leaves_of(t, 0, 0))
        return self._leaves[key]

    def _leaves_of(self, t, host, dos):
        """(host offset, DOS offset, size or 0 for a pointer, pointer type) of
        the runs of a type."""
        if not self.has_pointer(t):
            yield host, dos, self.host_size(t), None
        elif t[0] == 'p':
            yield host, dos, 0, t
        elif t[0] == 'a':
            for i in range(t[1]):
                yield from self._leaves_of(t[2], host + i * self.host_size(t[2]), dos + i * self.dos_size(t[2]))
        else:
            record, _size, fields = self.records[t[1]]
            if record == 'u':
                widest = max(fields, key=lambda f: self.dos_size(f[2]))
                yield from self._leaves_of(widest[2], host, dos)
                return
            shrink = 0
            for _name, at, field, bits in fields:
                if bits:
                    raise ValueError('bit field in a record with a pointer: ' + t[1])
                yield from self._leaves_of(field, host + at, dos + at - shrink)
                shrink += self.host_size(field) - self.dos_size(field)

    def dos_offset(self, t, at):
        """The DOS offset of a host offset of a type."""
        for h, d, size, _ in self.leaves(t):
            if h <= at < h + (size or 8):
                return d + at - h
        return at

    def field(self, t, name):
        """(DOS offset, type) of a field of a record."""
        _record, _size, fields = self.records[t[1]]
        shrink = 0
        for field, at, kind, bits in fields:
            if field == name:
                return at - shrink, kind
            if not bits:
                shrink += self.host_size(kind) - self.dos_size(kind)
        raise KeyError(name)


# ---- the two sides ----------------------------------------------------------

class Region:
    """count elements of one type at a place of each side."""

    def __init__(self, name, element, count, dos, host):
        self.name, self.element, self.count = name, element, count
        self.dos, self.host = dos, host         # DOS linear address, host address


class Stub:
    """A function of both sides replaced by a Python function of its
    arguments (integers; pointers in canonical form). Calls are recorded."""

    def __init__(self, name, function=lambda *arguments: 0, raw=False):
        """raw: the function gets the side ('dos' or 'host' access to memory)
        and pointers as addresses of that side."""
        self.name, self.function, self.raw = name, function, raw
        # sided: the function gets 0 (DOS) or 1 (host) in front; silent: the
        # call is not listed; host_only: the original has no such function
        self.sided = self.silent = self.host_only = False


class Access:
    def __init__(self, read, write):
        self.read, self.write = read, write

    def string(self, address):
        out = bytearray()
        while True:
            byte = self.read(address + len(out), 1)
            if byte == b'\0' or len(out) > 200:
                return out.decode('latin1')
            out += byte


class DosStop(Exception):
    pass


class Sides:
    def __init__(self, shared, types):
        self.types = Types(types)
        self.variables, self.functions = types['variables'], types['functions']
        self.pointees = types['pointees']
        self.lib = ctypes.CDLL(str(shared))
        self.symbols = nm(shared)
        probe = next(n for n, (_, _, k) in self.symbols.items() if k == 'D' and n in self.variables)
        self.base = ctypes.addressof(ctypes.c_char.in_dll(self.lib, probe)) - self.symbols[probe][0]
        self.sections = []
        listing = run('readelf', '-SW', shared)
        self.image = [self.base, self.base]
        for line in listing.splitlines():
            parts = line.replace('[ ', '[').split()
            if len(parts) > 7 and 'A' in parts[7]:
                self.image[1] = max(self.image[1], self.base + int(parts[3], 16) + int(parts[5], 16))
            if len(parts) > 5 and parts[1] in ('.data', '.bss'):
                self.sections.append((self.base + int(parts[3], 16), int(parts[5], 16)))
        self.memory = ctypes.addressof(ctypes.c_char.in_dll(self.lib, 'dos_memory'))
        self.m = m = machine()
        self.public = {}                # name without underscore -> DOS linear
        for name, (seg, off) in m.publics.items():
            if name.startswith('_'):
                s, o = m.symbol(name)
                self.public[name[1:]] = s * 16 + o
        self.code_end = m.load * 16 + min(start for n, (start, _) in m.segments.items() if n == '_FARDATA')
        self.dos_functions = {}
        for name, linear in self.public.items():
            if name in self.functions:
                self.dos_functions[linear] = name
                seg = m.publics['_' + name][0] + m.load
                if linear >= 0x60000 and seg * 16 < 0x60000:    # an overlay: also its stub entry
                    try:
                        s, o = m.stub_address('_' + name)
                        self.dos_functions[s * 16 + o] = name
                    except KeyError:
                        pass
        self.shared_variables = {
            n: t for n, t in self.variables.items()
            if n in self.public and n in self.symbols and self.symbols[n][2] in 'DBR' and t[0] != '?'}
        self.host_functions = {self.base + a: n for n, (a, _, k) in self.symbols.items()
                               if k in 'Tt' and n in self.functions}
        ordered = sorted((self.base + a, size, n) for n, (a, size, k) in self.symbols.items() if k in 'DBRdbr')
        self.host_objects, self.host_starts = ordered, [o[0] for o in ordered]
        # A variable ends at the next public at the latest (the library has
        # some arrays longer than the original).
        starts = sorted(set(self.public.values()))
        dos = sorted((self.public[n], min(self.types.dos_size(t), next(
            (a - self.public[n] for a in starts[bisect.bisect_right(starts, self.public[n]):]), 1 << 20)), n)
            for n, t in self.shared_variables.items() if n != 'graphics_row_offsets')
        # In the code segment, and 201 words only in DOS.
        dos = sorted(dos + [(self.public['graphics_row_offsets'], 402, 'graphics_row_offsets')])
        self.dos_objects, self.dos_starts = dos, [o[0] for o in dos]
        self.regions, self._cache = [], None
        self.stubs, self.calls = {}, []
        self._snapshot()
        m.on_int = {STOP: self._dos_stub}
        for number in range(256):
            if number not in (0, STOP):
                m.on_int[number] = self._interrupt
        self.ports = 0
        m.on_in = self._port

    # -- state ---------------------------------------------------------------

    def _snapshot(self):
        """What a call may change: DOS from the first data byte to the end of
        conventional memory below the stack and A0000h up; the data of the
        shared object."""
        m = self.m
        # 78000h: the back page of the real states, in front of the stack
        self.dos_spans = [(0, 0x400), (self.code_end, 0x60000 - self.code_end), (0x78000, 0x10000),
                          (0x90100, 0xff00), (0xa0000, 0x60000)]
        self.dos_saved = [bytes(m.uc.mem_read(a, n)) for a, n in self.dos_spans]
        # state of the DOS side that is restored and not compared: the code
        # segment, once the drivers keep pointers in it (screen)
        self.code_spans, self.code_saved = [], []
        self.host_saved = [ctypes.string_at(a, n) for a, n in self.sections]

    def save(self):
        """The whole state, for restore()."""
        return ([bytes(self.m.uc.mem_read(a, n)) for a, n in self.dos_spans],
                [ctypes.string_at(a, n) for a, n in self.sections], list(self.regions),
                [bytes(self.m.uc.mem_read(a, n)) for a, n in self.code_spans])

    def restore(self, state):
        """Make a saved state the one that reset() returns to."""
        self.dos_saved, self.host_saved, self.regions = state[0], state[1], list(state[2])
        self.code_saved = state[3]
        self._cache = None
        self.reset()

    def reset(self):
        for (address, _), data in zip(self.dos_spans, self.dos_saved):
            self.m.uc.mem_write(address, data)
        for (address, size), data in zip(self.sections, self.host_saved):
            ctypes.memmove(address, data, size)
        for (address, _), data in zip(self.code_spans, self.code_saved):
            self.m.uc.mem_write(address, data)
        self.calls = [[], []]
        self.ports = 0

    def dos_bytes(self, linear, size):
        return bytes(self.m.uc.mem_read(linear, size))

    def host_bytes(self, address, size):
        return ctypes.string_at(address, size)

    # -- pointers ------------------------------------------------------------

    def _in_region(self, address, host):
        for r in self.regions:
            start = r.host if host else r.dos
            size = self.types.host_size(r.element) if host else self.types.dos_size(r.element)
            if start <= address < start + size * r.count:
                n, o = divmod(address - start, size)
                if host and o and self.types.has_pointer(r.element):
                    o = self.types.dos_offset(r.element, o)
                return ('region', r.name, n, o)
        return None

    def _string(self, read, address):
        data = read(address, 64)
        return ('str', data[:data.find(0)] if 0 in data else data)

    def host_target(self, pointer):
        if not pointer:
            return None
        found = self._in_region(pointer, True)
        if found:
            return found
        if self.memory <= pointer < self.memory + 0x110000:
            return ('abs', pointer - self.memory)
        if pointer in self.host_functions:
            name = self.host_functions[pointer]
            return ('func', name) if name in self.public else ('code',)
        i = bisect.bisect_right(self.host_starts, pointer) - 1
        if i >= 0:
            start, size, name = self.host_objects[i]
            if pointer < start + size and name in self.shared_variables:
                offset, t = pointer - start, self.shared_variables[name]
                if self.types.has_pointer(t):
                    offset = self.types.dos_offset(t, offset)
                return ('sym', name, offset)
        if self.image[0] <= pointer < self.image[1] - 64:
            return self._string(self.host_bytes, pointer)
        return ('wild', pointer)        # reading it could end the harness

    def dos_target(self, off, seg):
        if not off and not seg:
            return None
        linear = seg * 16 + off
        found = self._in_region(linear, False)
        if found:
            return found
        if linear in self.dos_functions:
            return ('func', self.dos_functions[linear])
        i = bisect.bisect_right(self.dos_starts, linear) - 1
        if i >= 0:
            start, size, name = self.dos_objects[i]
            if linear < start + size:
                return ('sym', name, linear - start)
        if linear < self.code_end:
            return ('code',)        # a routine without a public
        if linear >= 0x60000:
            return ('abs', linear)
        return self._string(self.dos_bytes, min(linear, 0x10ffc0))

    def canon_dos(self, t, data):
        if not self.types.has_pointer(t):
            return bytes(data), ()
        data, pointers = bytearray(data), []
        for _h, d, size, pointer in self.types.leaves(t):
            if pointer:
                pointers.append((d, self.dos_target(*struct.unpack_from('<HH', data, d))))
                data[d:d + 4] = bytes(4)
        return bytes(data), tuple(pointers)

    def canon_host(self, t, data):
        if not self.types.has_pointer(t):
            return bytes(data), ()
        out, pointers = bytearray(self.types.dos_size(t)), []
        for h, d, size, pointer in self.types.leaves(t):
            if pointer:
                pointers.append((d, self.host_target(struct.unpack_from('<Q', data, h)[0])))
            else:
                out[d:d + size] = data[h:h + size]
        return bytes(out), tuple(pointers)

    # -- writing state on both sides -----------------------------------------

    def set(self, name, data, offset=0):
        """Bytes into a global without pointers, or into its leading part."""
        linear = self.public[name]
        self.m.uc.mem_write(linear + offset, bytes(data))
        ctypes.memmove(self.base + self.symbols[name][0] + offset, bytes(data), len(data))

    def set_int(self, name, value, size=2, offset=0):
        self.set(name, (value & (1 << 8 * size) - 1).to_bytes(size, 'little'), offset)

    def add_region(self, name, element, count, dos, host_offset=None):
        """A block of count elements at DOS linear `dos` and at the same
        offset of the host's dos_memory."""
        region = Region(name, element, count, dos, self.memory + (dos if host_offset is None else host_offset))
        self.regions = [r for r in self.regions if r.name != name] + [region]
        self._cache = None
        return region

    def point(self, name, region, element=0, offset=0):
        """Make a global far pointer, or one element of an array of them, point
        into a region, on both sides."""
        r = next(r for r in self.regions if r.name == region)
        far = self.place(('region', region, element))[0]
        self.m.uc.mem_write(self.public[name] + offset * 4, struct.pack('<HH', *far))
        address = r.host + element * self.types.host_size(r.element)
        ctypes.memmove(self.base + self.symbols[name][0] + offset * 8, struct.pack('<Q', address), 8)

    def point_field(self, name, field, region, element=0):
        """Make a far pointer field of a global record point into a region."""
        t = self.variables[name]
        at = self.types.field(t, field)[0]
        host = next(a for f, a, _, _ in self.types.records[t[1]][2] if f == field)
        far, address = self.place(('region', region, element))
        self.m.uc.mem_write(self.public[name] + at, struct.pack('<HH', *far))
        ctypes.memmove(self.base + self.symbols[name][0] + host, struct.pack('<Q', address), 8)

    def set_far_at(self, region, element, dos_offset, host_offset, value):
        """Make a pointer inside one element of a region point at value, an
        argument as place() takes it."""
        r = next(r for r in self.regions if r.name == region)
        far, address = self.place(value)
        self.m.uc.mem_write(r.dos + element * self.types.dos_size(r.element) + dos_offset, struct.pack('<HH', *far))
        ctypes.memmove(r.host + element * self.types.host_size(r.element) + host_offset,
                       struct.pack('<Q', address or 0), 8)

    def point_table(self, name, table, element):
        """Make a global pointer point at one element of a global array."""
        t = self.variables[table][2]
        far = self.place(('sym', table, element * self.types.dos_size(t)))[0]
        self.m.uc.mem_write(self.public[name], struct.pack('<HH', *far))
        address = self.base + self.symbols[table][0] + element * self.types.host_size(t)
        ctypes.memmove(self.base + self.symbols[name][0], struct.pack('<Q', address), 8)

    def set_pointer(self, region, element, field, value):
        """Make the pointer field of one element of a region point at value."""
        r = next(r for r in self.regions if r.name == region)
        at = self.types.field(r.element, field)[0]
        host = next(a for f, a, _, _ in self.types.records[r.element[1]][2] if f == field)
        self.set_far_at(region, element, at, host, value)

    def fill(self, region, data):
        """The same bytes into a region without pointers."""
        r = next(r for r in self.regions if r.name == region)
        assert not self.types.has_pointer(r.element)
        self.m.uc.mem_write(r.dos, bytes(data))
        ctypes.memmove(r.host, bytes(data), len(data))

    # -- stubs ---------------------------------------------------------------

    def plant(self, stubs):
        """Replace these functions on both sides."""
        libc = ctypes.CDLL(None)
        for stub in stubs:
            name = stub.name
            self.stubs[name] = stub
            signature = self.functions[name]
            # DOS: INT 60h, RETF at the entry.
            if not stub.host_only:
                linear = self.public[name]
                self.m.uc.mem_write(linear, bytes((0xcd, STOP, 0xcb)))
                self.stubs[linear] = stub
            # Host: jump to a callback from the NOPs of the entry.
            result = self._ctype(signature['result'])
            arguments = [self._ctype(a) for a in signature['arguments']]
            callback = ctypes.CFUNCTYPE(result, *arguments)(self._host_stub(stub, signature))
            stub.keep = callback
            address = ctypes.cast(getattr(self.lib, name), ctypes.c_void_p).value
            page = address & ~(mmap.PAGESIZE - 1)
            if libc.mprotect(ctypes.c_void_p(page), 2 * mmap.PAGESIZE, 7):
                raise OSError('mprotect')
            code = b'\x48\xb8' + ctypes.cast(callback, ctypes.c_void_p).value.to_bytes(8, 'little') + b'\xff\xe0'
            found = ctypes.string_at(address, 20)
            start = 4 if found.startswith(b'\xf3\x0f\x1e\xfa') else 0
            assert found[start:start + len(code)] == b'\x90' * len(code) or found[start:start + 2] == b'\x48\xb8', (
                name, found.hex())
            ctypes.memmove(address + start, code, len(code))

    def _host_stub(self, stub, signature):
        def call(*arguments):
            side = (1,) if stub.sided else ()
            if stub.raw:
                if not stub.silent:
                    self.calls[1].append((stub.name,))
                result = stub.function(*side, Access(ctypes.string_at, lambda a, d: ctypes.memmove(a, d, len(d))),
                                       *[v or 0 for v in arguments])
                return result if signature['result'][0] != 'v' else None
            values = tuple(self.host_target(v or 0) if t[0] == 'p' else v
                           for v, t in zip(arguments, signature['arguments']))
            if not stub.silent:
                self.calls[1].append((stub.name, values))
            result = stub.function(*side, *values)      # a void one may act
            return result if signature['result'][0] != 'v' else None
        return call

    def _dos_stub(self, m):
        linear = m.reg('cs') * 16 + m.reg('ip') - 2
        stub = self.stubs.get(linear)
        if stub is None:
            raise DosStop('INT %02Xh in the program' % STOP)
        signature = self.functions[stub.name]
        sp, values = m.reg('sp') + 4, []
        for t in signature['arguments']:
            size = self.types.dos_size(t)
            words = max(1, size // 2)
            raw = b''.join(m.read(m.reg('ss'), (sp + 2 * i) & 0xffff, 2) for i in range(words))
            sp += 2 * words
            if t[0] == 'p' and stub.raw:
                off, seg = struct.unpack('<HH', raw)
                values.append(seg * 16 + off)
            elif t[0] == 'p':
                values.append(self.dos_target(*struct.unpack('<HH', raw)))
            else:
                values.append(int.from_bytes(raw[:size], 'little', signed=t[0] == 'i' and t[2]))
        side = (0,) if stub.sided else ()
        if stub.raw:
            if not stub.silent:
                self.calls[0].append((stub.name,))
            result = stub.function(*side, Access(self.dos_bytes, lambda a, d: m.uc.mem_write(a, bytes(d))),
                                   *values) or 0
        else:
            if not stub.silent:
                self.calls[0].append((stub.name, tuple(values)))
            result = stub.function(*side, *values)
            if signature['result'][0] == 'v':
                result = 0
        m.set_reg('ax', result & 0xffff)
        if signature['result'][0] != 'v' and self.types.dos_size(signature['result']) == 4:
            m.set_reg('dx', result >> 16 & 0xffff)

    def _interrupt(self, m):
        raise DosStop('INT %02Xh/%02X' % (self._number(m), m.reg('ah')))

    def _number(self, m):
        return m.read(m.reg('cs'), (m.reg('ip') - 1) & 0xffff, 1)[0]

    port_limit = 100

    def _port(self, port, size):
        self.ports += 1
        if self.ports > self.port_limit:
            raise DosStop('polls port %Xh' % port)
        return 8 * (self.ports & 1)

    # -- calling -------------------------------------------------------------

    def _ctype(self, t):
        if t[0] == 'v':
            return None
        if t[0] == 'p':
            return ctypes.c_void_p
        if t[0] == 'i':
            return getattr(ctypes, 'c_%sint%d' % ('' if t[2] else 'u', 8 * t[1]))
        if t[0] == 'r' and self.types.host_size(t) in (1, 2, 4):
            return getattr(ctypes, 'c_uint%d' % (8 * self.types.host_size(t)))
        raise ValueError('cannot pass %r' % t)

    fixed_only = ()     # variadic functions that may be run with no more arguments

    def call(self, name, arguments, limit=2_000_000):
        """arguments: an int per integer or small record, and for a pointer
        ('region', name, element[, offset]), ('sym', name) or None. Returns
        the two results in canonical form."""
        signature = self.functions[name]
        if signature['varargs'] and name not in self.fixed_only:
            raise ValueError('variable arguments')
        words, values, kinds = [], [], []
        for value, t in zip(arguments, signature['arguments']):
            kinds.append(self._ctype(t))
            if t[0] == 'p':
                far, address = self.place(value)
                words += far
                values.append(address)
            else:
                size = self.types.dos_size(t)
                raw = value & (1 << 8 * size) - 1
                if size == 1 and t[0] == 'i' and t[2] and raw & 0x80:
                    raw |= 0xff00
                words += [raw >> 16 * i & 0xffff for i in range(max(1, size // 2))]
                values.append(value)
        result = signature['result']
        function = getattr(self.lib, name)
        function.restype = self._ctype(result)
        function.argtypes = kinds
        try:
            ax, dx = self.m.call('_' + name, *words, limit=limit)
        except (RuntimeError, DosStop) as error:
            raise DosStop(str(error)) from None
        got = function(*values)
        if result[0] == 'v':
            return None, None
        if result[0] == 'p':
            return self.dos_target(ax, dx), self.host_target(got or 0)
        size = self.types.dos_size(result)
        mask = (1 << 8 * size) - 1
        return (dx << 16 | ax) & mask, got & mask

    def place(self, value):
        """(DOS offset and segment, host address) of a pointer argument. A
        pointer into a region has the form the program makes: the segment of
        the block and an offset from it, so that comparing pointers as two
        words works."""
        if value is None:
            return (0, 0), None
        if value[0] == 'region':
            r = next(r for r in self.regions if r.name == value[1])
            element = value[2]
            offset = value[3] if len(value) > 3 else 0
            host = offset
            if offset and self.types.has_pointer(r.element):
                host = next(h + offset - d for h, d, size, _ in self.types.leaves(r.element)
                            if d <= offset < d + (size or 4))
            return (((r.dos & 15) + element * self.types.dos_size(r.element) + offset, r.dos >> 4),
                    r.host + element * self.types.host_size(r.element) + host)
        if value[0] == 'func':
            name = value[1]
            try:
                seg, off = self.m.stub_address('_' + name)
            except KeyError:
                seg, off = self.m.symbol('_' + name)
            return (off, seg), self.base + self.symbols[name][0]
        offset = value[2] if len(value) > 2 else 0
        linear = self.public[value[1]] + offset
        far = (linear - self.m.dgroup * 16, self.m.dgroup)
        if not 0 <= far[0] <= 0xffff:       # not in DGROUP
            far = (linear & 15, linear >> 4)
        return (far,
                self.base + self.symbols[value[1]][0] + offset)

    # -- comparing -----------------------------------------------------------

    def mark(self):
        """The state in front of a call."""
        self.before_dos = [bytes(self.m.uc.mem_read(a, n)) for a, n in self.dos_spans]
        self.before_host = [ctypes.string_at(a, n) for a, n in self.sections]

    def _was(self, spans, saved, address, size):
        for (start, length), data in zip(spans, saved):
            if start <= address < start + length:
                return data[address - start:address - start + size]
        return None

    left_out = TIME         # variables and blocks that are not compared

    def _items(self):
        """(name, type, DOS address, DOS size, host address, host size)."""
        if self._cache is None:
            items = [(n, t, self.public[n], self.base + self.symbols[n][0]) for n, t in self.shared_variables.items()
                     if n not in self.left_out]
            items += [(r.name, ['a', r.count, r.element], r.dos, r.host) for r in self.regions
                      if r.name not in self.left_out]
            self._cache = [(n, t, d, self.types.dos_size(t), h, self.types.host_size(t)) for n, t, d, h in items]
        return self._cache

    @staticmethod
    def _changed(spans, before, now):
        """Sorted starts of the 64-byte pieces that differ."""
        starts = []
        for (address, _), a, b in zip(spans, before, now):
            if a == b:
                continue
            for i in range(0, len(a), 4096):
                if a[i:i + 4096] != b[i:i + 4096]:
                    starts += [address + j for j in range(i, min(i + 4096, len(a)), 64) if a[j:j + 64] != b[j:j + 64]]
        return starts

    @staticmethod
    def _overlaps(starts, address, size):
        i = bisect.bisect_right(starts, address - 64)
        return i < len(starts) and starts[i] < address + size

    def _without_header(self, dos_now, host_now):
        """An animation opened in the back page (wsa_open) keeps two pointers
        at +Ah of its header: far pointers in DOS, not so on the host. Their
        eight bytes are left out of that page and of a copy of them, where
        each side shows the bytes of its own header."""
        page = next((r for r in self.regions if r.name == 'page_back'), None)
        if page is None:
            return dos_now, host_now
        mine = bytes(self.m.uc.mem_read(page.dos + 10, 8))
        if not 0 <= int.from_bytes(mine[2:4], 'little') - (page.dos >> 4) < 0x1000:
            return dos_now, host_now
        theirs = self.host_bytes(page.host + 10, 8)
        a, b = bytearray(dos_now), bytearray(host_now)
        at = dos_now.find(mine)
        while at >= 0:                  # the copy may be of a part of the page
            if host_now[at:at + 8] == theirs:
                a[at:at + 8] = b[at:at + 8] = bytes(8)
            at = dos_now.find(mine, at + 8)
        return bytes(a), bytes(b)

    def differences(self, everything=False):
        """([(what, DOS, host)], names of the globals a side has changed)."""
        out, changed = [], []
        now_dos = [bytes(self.m.uc.mem_read(a, n)) for a, n in self.dos_spans]
        now_host = [ctypes.string_at(a, n) for a, n in self.sections]
        dos_changed = self._changed(self.dos_spans, self.before_dos, now_dos)
        host_changed = self._changed(self.sections, self.before_host, now_host)
        for name, t, dos, dos_size, host, host_size in self._items():
            if not (everything or self._overlaps(dos_changed, dos, dos_size) or
                    self._overlaps(host_changed, host, host_size)):
                continue
            dos_now = self._was(self.dos_spans, now_dos, dos, dos_size)
            if dos_now is None:
                continue
            host_now = self._was(self.sections, now_host, host, host_size)
            if host_now is None:
                host_now = self.host_bytes(host, host_size)
            touched = everything or dos_now != self._was(self.dos_spans, self.before_dos, dos, dos_size) or \
                host_now != self._was(self.sections, self.before_host, host, host_size)
            if not touched:
                continue
            changed.append(name)
            if name == 'language_file_name_buffer':
                # P1: the port copies the name with strncpy, DOS 14 bytes;
                # only the string is read
                dos_now, host_now = (s[:s.find(0) + 1] or s for s in (dos_now, host_now))
            if name == 'window_movie':
                # the same pointers, and P1 again for the 13 bytes of the name behind them
                dos_now, host_now = (s[:10] + bytes(8) + s[18:31].split(b'\0')[0].ljust(13, b'\0') + s[31:]
                                     for s in (dos_now, host_now))
            if name in ('page_back', 'screen', 'back'):
                dos_now, host_now = self._without_header(dos_now, host_now)
            a, b = self.canon_dos(t, dos_now), self.canon_host(t, host_now)
            if a != b:
                if a[0] != b[0]:
                    at = next(i for i in range(len(a[0])) if i >= len(b[0]) or a[0][i] != b[0][i])
                    out.append(('%s +%X' % (name, at), a[0][at:at + 4].hex(), b[0][at:at + 4].hex()))
                else:
                    i = next(i for i, (p, q) in enumerate(zip(a[1], b[1])) if p != q)
                    out.append(('%s +%X' % (name, a[1][i][0]), a[1][i][1], b[1][i][1]))
        return out, changed

    def put(self, region, element, data):
        """DOS-layout bytes into one element of a region on both sides; pointer
        fields become null."""
        r = next(r for r in self.regions if r.name == region)
        size = self.types.dos_size(r.element)
        data = bytearray(data)
        host = bytearray(self.types.host_size(r.element))
        for h, d, n, pointer in self.types.leaves(r.element):
            if pointer:
                data[d:d + 4] = bytes(4)
            else:
                host[h:h + n] = data[d:d + n]
        self.m.uc.mem_write(r.dos + element * size, bytes(data))
        ctypes.memmove(r.host + element * len(host), bytes(host), len(host))

    def put_field(self, region, element, dos_offset, data):
        """Bytes of one field without pointers into an element, both sides."""
        r = next(r for r in self.regions if r.name == region)
        self.m.uc.mem_write(r.dos + element * self.types.dos_size(r.element) + dos_offset, bytes(data))
        host = next(h + dos_offset - d for h, d, size, _ in self.types.leaves(r.element)
                    if d <= dos_offset < d + (size or 4))
        ctypes.memmove(r.host + element * self.types.host_size(r.element) + host, bytes(data), len(data))

    def get(self, region, element):
        """The DOS bytes of one element."""
        r = next(r for r in self.regions if r.name == region)
        size = self.types.dos_size(r.element)
        return bytearray(self.m.uc.mem_read(r.dos + element * size, size))
