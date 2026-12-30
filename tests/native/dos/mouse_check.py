"""Check the five mouse files of src/native/dos/engine/input against the
original: mousedrv.c, mousehid.c, mousespr.c, mousemov.c, mouselim.c.

  python3 tests/native/dos/mouse_check.py

Both sides get the same events and calls; after every step all variables of
the six input modules, what the mouse driver was told, and the calls to the
drawing, memory and file routines with their arguments are compared (see
keyboard_rig.py). Where it says "doubled", the driver of the original counts
640 columns and the C still works in screen coordinates.
Not compared: the drawing (raster_draw and the page routines are stubs, the same
on both sides), a real mouse driver, mouse_sprite_update without a buffer and a
grid step of -1, where the original divides by zero.
"""
import ctypes as C
import struct

from keyboard_rig import SLOT, SLOTS, Difference, Pair, run, signed

EDGES = (0, 1, 2, 7, 8, 9, 159, 160, 161, 199, 200, 311, 312, 318, 319, 320, 639, 640,
         0x7FFF, 0x8000, 0x8001, 0xFFFF, 0xFFF8, 0xFFF0)


def place(r, limit):
    """A coordinate: mostly on the screen, sometimes anything."""
    k = r.random()
    return r.randrange(limit) if k < 0.75 else r.choice(EDGES) if k < 0.93 else r.randrange(0x10000)


def pointer(p, name, slot):
    """A far pointer variable: a slot of the buffers, or none."""
    seg = 0 if slot is None else p.arena + slot * SLOT // 16
    p.m.write(*p.m.symbol('_' + name), struct.pack('<HH', 0, seg))
    p.pointers[name].value = None if slot is None else C.addressof(p.arena_c) + slot * SLOT


def driver(p, doubled):
    """How the original's driver counts columns; mouse_x_doubled agrees."""
    p.doubled = doubled
    p.m.set_word(*p.m.symbol('_mouse_x_doubled'), doubled)


def handler(p, on):
    p.handler = p.handler_c.value = on


def start(p, r, odd=0.15):
    """The state of a running game, or with the chance odd anything."""
    def pick(usual, other):
        return other if r.random() < odd else usual
    p.set('mouse_x', place(r, 320))
    p.set('mouse_y', place(r, 200))
    p.set('mouse_last_x', p.get('mouse_x') if r.random() < 0.2 else place(r, 320))
    p.set('mouse_last_y', p.get('mouse_y') if r.random() < 0.2 else place(r, 200))
    p.set('mouse_left', 0)
    p.set('mouse_top', 0)
    p.set('mouse_right', 319)
    p.set('mouse_bottom', 199)
    p.set('mouse_present', pick(1, 0))
    p.set('mouse_disabled', pick(0, 1))
    p.set('mouse_events_enabled', pick(1, 0))
    p.set('mouse_lock', pick(0, r.randrange(3)))
    p.set('mouse_hide_depth', r.choice((0, 0, 0, 1, 2, 0xFFFF)))
    p.set('mouse_hide_area_state', r.choice((0, 0, 0x8001, 0xC001, 0x8002, 0x80FF, 0x4000, 0xC0FF,
                                             0xC081)))
    for low, high, limit in (('left', 'right', 320), ('top', 'bottom', 200)):
        ends = [r.randrange(limit), r.randrange(limit)]
        if r.random() < 0.8:
            ends.sort()
        p.set('mouse_hide_area_' + low, ends[0])
        p.set('mouse_hide_area_' + high, ends[1])
    p.set('mouse_buttons', r.randrange(4))
    for name in ('mouse_x_step', 'mouse_y_step', 'mouse_x_origin', 'mouse_y_origin'):
        p.set(name, pick(0, r.choice((1, 2, 8, 16, 0xFFFD, r.randrange(1, 0x7FFF)))))
    p.set('input_flags', r.choice((0x0211, 0x0211, 0x3211, r.randrange(0x4000))))
    p.set('recording_mode', pick(0, r.randrange(3)))
    p.set('recording_file', 5)
    p.set('file_activity', pick(0, 1))
    p.set_code('read_index', b'\0\0')
    p.set_code('write_index', b'\0\0')
    rect = [r.randrange(40), r.randrange(200), r.choice((0, 3, 4)), r.randrange(1, 33)]
    p.m.write(*p.m.symbol('_mouse_saved_rect'), struct.pack('<4h', *rect))
    p.rect[:] = rect
    p.set('mouse_height', r.randrange(1, 33))
    p.set('mouse_width_columns', r.randrange(2, 7))
    p.set('mouse_hot_x', r.choice((0, 5, 8, r.randrange(40))))
    p.set('mouse_hot_y', r.choice((0, 8, r.randrange(32))))
    pointer(p, 'mouse_backing', r.choice((None, 1, 2)))
    pointer(p, 'mouse_sprite', r.choice((None, 3, 4)))
    pointer(p, 'mouse_record', r.choice((None, None, 5)))


def events(mutation, quick):
    """mouse_callback behind dos_mouse_event, a player's moves."""
    p = Pair(21, mutation)
    r = p.random
    drawn = 0
    for _ in range(150 if quick else 2500):
        start(p, r)
        driver(p, int(r.random() < 0.3))
        handler(p, 1)
        x, y, buttons = r.randrange(320), r.randrange(200), 0
        for _ in range(15):
            if r.random() < 0.4:
                buttons = r.choice((0, 0, 1, 2, 3, 4, r.randrange(0x10000)))
            if r.random() < 0.7:
                x += r.randrange(-20, 21)
                y += r.randrange(-20, 21)
            elif r.random() < 0.5:
                x, y = r.randrange(320), r.randrange(200)
            x, y = min(max(x, 0), 319), min(max(y, 0), 199)
            before = p.get('mouse_last_x'), p.get('mouse_last_y')
            p.mouse_event(x, y, buttons)
            drawn += before != (p.get('mouse_last_x'), p.get('mouse_last_y'))
            if r.random() < 0.1:
                p.set('mouse_lock', 0)
    return 'mouse_callback, mouse_button_event: %d comparisons, %d with a move' % (
        p.steps, drawn)


def anywhere(mutation, quick):
    """The callback with any x and y, also some no driver would give."""
    p = Pair(22, mutation)
    r = p.random
    for _ in range(600 if quick else 12000):
        start(p, r, 0.3)
        handler(p, 1)
        x, y = place(r, 320), place(r, 200)
        if r.random() < 0.6:                    # at an edge of the area, or by it
            x = p.get('mouse_hide_area_' + r.choice(('left', 'right'))) + r.randrange(-1, 2)
            y = p.get('mouse_hide_area_' + r.choice(('top', 'bottom'))) + r.randrange(-1, 2)
            if r.random() < 0.5:
                y = (p.get('mouse_hide_area_top') + p.get('mouse_hide_area_bottom')) // 2
            p.set('mouse_hide_depth', 0)
            p.set('mouse_disabled', 0)
        p.mouse_event(signed(x), signed(y), r.randrange(8))
    return 'mouse_callback, any coordinates: %d comparisons' % p.steps


def refresh(mutation, quick):
    p = Pair(23, mutation)
    r = p.random
    for _ in range(600 if quick else 12000):
        start(p, r)
        p.set('recording_mode', r.choice((0, 2, 2)))    # recording: see notes
        p.call('mouse_refresh', value=False)
    return 'mouse_refresh: %d comparisons' % p.steps


def hiding(mutation, quick):
    """The six routines of mousehid.c in any order."""
    p = Pair(24, mutation)
    r = p.random
    for _ in range(120 if quick else 2500):
        start(p, r)
        p.set('mouse_lock', 0)
        for _ in range(12):
            name = r.choice(('mouse_hide_unlocked', 'mouse_show_unlocked', 'mouse_hide',
                             'mouse_show', 'mouse_show', 'mouse_hide_in_area',
                             'mouse_hide_in_area', 'mouse_show_from_area'))
            if name == 'mouse_hide_in_area':
                x, y = place(r, 320), place(r, 200)
                if r.random() < 0.4:            # so that an edge meets the pointer
                    x = p.get('mouse_x') - p.get('mouse_hot_x') + r.randrange(-1, 2)
                    y = p.get('mouse_y') - p.get('mouse_hot_y') + r.randrange(-1, 2)
                to_x, to_y = x + r.randrange(-10, 120), y + r.randrange(-10, 80)
                if r.random() < 0.3:
                    x, y, to_x, to_y = x - 40, y - 20, x, y + 20
                p.call(name, x, y, to_x, to_y, value=False)
            else:
                p.call(name, value=False)
            if r.random() < 0.3:
                p.set('mouse_x', place(r, 320))
                p.set('mouse_y', place(r, 200))
            if r.random() < 0.1:
                p.set('mouse_hide_depth', r.choice((0, 1, 0xFFFF)))
    return 'hide, show, hide_in_area, show_from_area: %d comparisons' % p.steps


def moving(mutation, quick):
    """mouse_limits, mouse_absolute, mouse_relative, mouse_in_rect."""
    p = Pair(25, mutation)
    r = p.random
    inside = 0
    for _ in range(120 if quick else 2500):
        start(p, r)
        p.set('mouse_lock', 0)
        driver(p, r.randrange(2))
        for _ in range(12):
            name = r.choice(('mouse_limits', 'mouse_absolute', 'mouse_relative', 'mouse_in_rect'))
            words = [place(r, 320), place(r, 200)]
            if name in ('mouse_limits', 'mouse_in_rect'):
                words += [place(r, 320), place(r, 200)]
            if name == 'mouse_in_rect' and r.random() < 0.7:
                x, y = p.get('mouse_x'), p.get('mouse_y')
                words = [x + r.choice((-1, 0, 1, -30)), y + r.choice((-1, 0, 1, -30)),
                         x + r.choice((-1, 0, 1, 30)), y + r.choice((-1, 0, 1, 30))]
            got = p.call(name, *words, value=name == 'mouse_in_rect')
            inside += got == 1
    return 'limits, absolute, relative, in_rect: %d comparisons, %d times inside' % (
        p.steps, inside)


def begin_end(mutation, quick):
    """mouse_initialize, mouse_shutdown with each kind of driver."""
    p = Pair(26, mutation)
    r = p.random
    for _ in range(100 if quick else 1500):
        start(p, r)
        handler(p, 0)
        # 0, 1: a driver, plain or doubled. No driver: 2 no vector, 3 a
        # vector to an IRET, 4 no answer.
        kind = r.randrange(5)
        driver(p, int(kind == 1))
        p.m.set_word(*p.m.symbol('_mouse_x_doubled'), r.randrange(3))
        p.installed = p.installed_c.value = int(kind < 2)
        vector = {2: (0, 0), 3: p.absent_vector}.get(kind, p.present_vector)
        p.vectors[0x33] = vector[1], vector[0]
        p.call('mouse_initialize')
        doubled = p.m.word(*p.m.symbol('_mouse_x_doubled'))
        if kind < 2 and (doubled, p.vars['mouse_x_doubled'].value) != (kind, 0):
            raise Difference('mouse_x_doubled: %d for a driver of kind %d' % (doubled, kind))
        p.mouse_event(r.randrange(320), r.randrange(200), r.randrange(4))
        if r.random() < 0.2:                # the program never clears it by itself
            p.set('mouse_present', 0)
        p.call('mouse_shutdown', value=False)
        p.mouse_event(r.randrange(320), r.randrange(200), r.randrange(4))
    return 'mouse_initialize, mouse_shutdown: %d comparisons' % p.steps


def sprites(mutation, quick):
    """mouse_sprite_update with packed and unpacked shapes, and with memory
    that runs out."""
    p = Pair(27, mutation)
    r, m = p.random, p.m
    failures = 0
    for _ in range(120 if quick else 1500):
        start(p, r)
        p.set('mouse_lock', 0)
        capacities = r.random() < 0.5
        for name, high in (('mouse_backing_capacity', 3000), ('mouse_sprite_capacity', 900)):
            full = capacities and p.pointers[name[:-9]].value       # a size needs a buffer
            p.set(name, r.choice((0, high, 0x8000, r.randrange(high))) if full else 0)
        for _ in range(4):
            width, height = r.randrange(1, 41), r.randrange(1, 33)
            flags = r.choice((0, 1, 2, 3)) | r.choice((0, 0, 0x100))
            decoded = r.choice((width * height, width * height, r.randrange(1, 1200)))
            head = 26 if flags & 1 else 10
            stored = head + decoded if flags & 2 else r.randrange(20, 400)
            data = struct.pack('<HBHBHH', flags, r.randrange(256), width, height, stored, decoded)
            data += bytes(r.randrange(256) for _ in range(2000 - len(data)))
            m.write(p.shape, 0, data)
            C.memmove(p.shape_c, data, len(data))
            p.free = r.choice((400000, 65536, 3000, 1000, 200, -1))
            p.fails = r.random() < 0.05
            p.free_c.value, p.fails_c.value = p.free, p.fails
            null = r.random() < 0.05
            hot = r.randrange(16), r.randrange(16)
            ax, dx = m.call('_mouse_sprite_update', *hot, 0, 0 if null else p.shape)
            ours = p.so.mouse_sprite_update(*hot, None if null else C.addressof(p.shape_c))
            a = p.arena_of(ax, dx)
            b = ours - C.addressof(p.arena_c) if ours else -1
            if a != b:
                raise Difference('mouse_sprite_update: original %d, C %d' % (a, b))
            p.compare('mouse_sprite_update')
            p.compare_arena('mouse_sprite_update')
            failures += p.get('mouse_hide_depth') != 0
            if r.random() < 0.5:
                p.set('mouse_hide_depth', r.choice((0, 0, 1)))
    return 'mouse_sprite_update: %d comparisons, %d left hidden' % (p.steps, failures)


def records(mutation, quick):
    """mouse_record_set (also over itself) and mouse_record_get."""
    p = Pair(28, mutation)
    r, m = p.random, p.m
    data = bytes(r.randrange(256) for _ in range(SLOT * SLOTS))
    m.write(p.arena, 0, data)
    C.memmove(p.arena_c, data, len(data))
    pointer(p, 'mouse_record', None)
    slot = 0
    for _ in range(200 if quick else 2000):
        if r.random() < 0.6:
            slot = r.randrange(SLOTS)
        near = r.choice((0, 0, 3, 8, 15, 100))
        m.call('_mouse_record_set', near, p.arena + slot * SLOT // 16)
        p.so.mouse_record_set(C.addressof(p.arena_c) + slot * SLOT + near)
        p.compare('mouse_record_set')
        p.compare_arena('mouse_record_set')
        ax, dx = m.call('_mouse_record_get')
        if p.arena_of(ax, dx) != p.so.mouse_record_get() - C.addressof(p.arena_c):
            raise Difference('mouse_record_get')
    return 'mouse_record_set, mouse_record_get: %d comparisons' % p.steps


def waiting(mutation, quick):
    """The waits for the lock: the C with the lock taken, which
    host_service() gives back, the original with it free."""
    p = Pair(29, mutation)
    r = p.random
    hook_type = C.CFUNCTYPE(None)
    hook = C.c_void_p.in_dll(p.so, 'test_host_hook')
    calls = {'mouse_hide': 0, 'mouse_show': 0, 'mouse_hide_in_area': 4,
             'mouse_show_from_area': 0, 'mouse_absolute': 2, 'mouse_relative': 2,
             'mouse_in_rect': 4, 'mouse_sprite_update': 0}
    left, waits = [0], 0

    def feed():
        left[0] -= 1
        if left[0] == 0:
            p.vars['mouse_lock'].value = 0
    keep = hook_type(feed)
    hook.value = C.cast(keep, C.c_void_p).value
    for _ in range(20 if quick else 200):
        for name, count in calls.items():
            start(p, r, 0)
            p.set('mouse_lock', 0)
            words = [place(r, 200) for _ in range(count)]
            left[0] = r.randrange(1, 6)
            waits += left[0]
            p.vars['mouse_lock'].value = 1
            if name == 'mouse_sprite_update':
                p.free = p.free_c.value = 0         # ends at the first test
                p.set('mouse_backing_capacity', 0)
                p.m.call('_mouse_sprite_update', 1, 2, 0, p.shape)
                p.so.mouse_sprite_update(1, 2, C.addressof(p.shape_c))
                p.compare(name)
            else:
                p.call(name, *words, value=name == 'mouse_in_rect')
            if left[0] > 0:
                raise Difference('%s did not wait for the lock' % name)
    hook.value = None
    return 'waiting for the lock: %d comparisons, %d calls of host_service' % (p.steps, waits)


CHECKS = [events, anywhere, refresh, hiding, moving, begin_end, sprites, records, waiting]

MUTATIONS = [
    ('mousedrv', '    if (changed & MOUSE_LEFT_BIT)', '    else if (changed & MOUSE_LEFT_BIT)'),
    ('mousedrv', 'if (x > SCREEN_X_MAX) x = SCREEN_X_MAX;', ''),
    ('mousedrv', '/ step * step + origin);', '/ step * step);'),
    ('mousedrv', 'if ((mouse_hide_area_state & both) != both) {',
     'if (!(mouse_hide_area_state & HIDE_AREA_HIDDEN)) {'),
    ('mousedrv', 'x <= mouse_hide_area_right', 'x < mouse_hide_area_right'),
    ('mousedrv', 'recording_mode == RECORDING_REPLAY || mouse_lock != 0', 'mouse_lock != 0'),
    ('mousedrv', 'return (int16_t)distance >= 1;', 'return distance >= 1;'),
    ('mousedrv', '    mouse_disabled = 1;\n', ''),
    ('mousedrv', 'mouse_x <= right', 'mouse_x < right'),
    ('mousedrv', 'if (mouse_present) dos', 'dos'),
    ('mousedrv', 'POINTER_RECORD_BYTES = 16', 'POINTER_RECORD_BYTES = 15'),
    ('mousedrv', 'mouse_last_y = (int16_t)y;', ''),
    ('mousehid', 'if (mouse_hide_depth == 0) mouse_hide_depth = 1;', ''),
    ('mousehid', '        mouse_saved_rect[2] = 0;\n', ''),
    ('mousehid', 'rows = (int16_t)(rows + y);', ''),
    ('mousehid', 'if (beyond >= 0) columns', 'if (beyond > 1) columns'),
    ('mousehid', 'if (right > SCREEN_X_MAX) right', 'if ((int16_t)right > SCREEN_X_MAX) right'),
    ('mousehid', 'if (right < mouse_hide_area_right)', 'if (right > mouse_hide_area_right)'),
    ('mousehid', 'if (level == 0) level = 1;', ''),
    ('mousehid', '(uint16_t)mouse_x <= mouse_hide_area_right',
     '(uint16_t)mouse_x < mouse_hide_area_right'),
    ('mousehid', '(--state & 0xff) == 0', '(--state & 0x7f) == 0'),
    ('mousespr', '*capacity >= (int16_t)bytes', '(uint16_t)*capacity >= bytes'),
    ('mousespr', 'mouse_sprite[0] |= SHAPE_UNCOMPRESSED;', ''),
    ('mousespr', '        *capacity = 0;\n', ''),
    ('mousespr', 'if (largest < bytes) return false;', 'if (largest <= 3000) return false;'),
    ('mousemov', 'value > high ? high', 'value > high ? low'),
    ('mousemov', 'mouse_last_x != mouse_x || mouse_last_y != mouse_y', 'mouse_last_x != mouse_x'),
    ('mouselim', 'mouse_top = clamp(y1 <= y2 ? y1 : y2, 199);', 'mouse_top = clamp(y1, 199);'),
    ('mouselim', '    if (mouse_present)\n', ''),
]

if __name__ == '__main__':
    run(CHECKS, MUTATIONS, __file__)
