#!/usr/bin/env python3
"""src/native/dos/engine/video/gfxptrs.c against the data of gfxptrs.asm in
the reference image: the seven pointers name the same seven objects, in the
same order, and the other 204 bytes are 0. Helpers: sprite_check.py."""
import ctypes as C
import struct

from sprite_check import VIDEO, SHIM, Difference, Machine, build

NAMES = ('font_current', 'page_segments', 'page_selected', 'memory_allocate',
         'memory_release', 'mouse_record_get', 'mouse_record_set')
TARGETS = r'''
unsigned char *font_current;
int16_t page_selected;
void memory_allocate(void) {}
void memory_release(void) {}
void mouse_record_get(void) {}
void mouse_record_set(void) {}
'''


def compare(defines=()):
    # page_selected is in the common shim already
    shim = SHIM.replace('int16_t graphics_mode, page_selected,', 'int16_t graphics_mode,')
    lib = build([VIDEO / 'gfxptrs.c'], defines, shim + TARGETS, 'gfxptrs')
    m = Machine()
    seg, off = m.symbol('_graphics_driver_state')
    original = m.read(seg, off, 232)
    state = (C.c_uint8 * (7 * 8 + 204)).in_dll(lib, 'graphics_driver_state')
    host = bytes(state)
    for i, name in enumerate(NAMES):
        o, s = struct.unpack_from('<HH', original, 4 * i)
        tseg, toff = m.symbol('_' + name)
        if s * 16 + o != tseg * 16 + toff:
            raise Difference('original pointer %d is not %s' % (i, name))
        got = struct.unpack_from('<Q', host, 8 * i)[0]
        want = C.addressof(C.c_char.in_dll(lib, name))
        if got != want:
            raise Difference('pointer %d is not %s' % (i, name))
    if original[28:] != bytes(204) or host[56:] != bytes(204):
        raise Difference('the unused entries are not 204 zero bytes')
    return len(NAMES)


def main():
    print('%-22s %d pointers and 204 zero bytes equal (static data)' % (
        'graphics_driver_state', compare()))
    try:
        compare(['GFXPTRS_MUTATE_FIRST=1'])
    except Difference as error:
        print('rejection: pointers moved by one are rejected (%s)' % error)
    else:
        raise SystemExit('rejection check failed: the mutated C passed')


if __name__ == '__main__':
    main()
