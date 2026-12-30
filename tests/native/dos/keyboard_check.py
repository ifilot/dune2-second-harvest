"""Check src/native/dos/engine/input/keyboard.c against the original.

  python3 tests/native/dos/keyboard_check.py

The original interrupt handler and routines (keyboard.asm) run in the bytes
of DUNE2.EXE under tools/dune2_port_emu.py, the C in a shared object; both
get the same scan codes and calls. After every step all variables of the six
input modules, the calls to other packages and the result are compared (see
keyboard_rig.py).

Not compared: the BIOS, whose bytes at 40:17h are given; writes to ports 20h and
61h; what inputrec.c records; loops that never end in a replay.
"""
import ctypes as C
import struct

from keyboard_rig import Difference, Pair, run

FILTERED = {0x1E, 0x2C, 0x39, 0x3A, 0x3C, 0x3E, 0x40, 0x5A, 0x80}
OFF, RECORD, REPLAY = 0, 1, 2
MODIFIERS = (0x2A, 0x36, 0x1D, 0x38, 0x3A, 0x45, 0x46)
E0_KEYS = (0x38, 0x1D, 0x52, 0x53, 0x4B, 0x47, 0x4F, 0x48, 0x50, 0x49, 0x51, 0x4D, 0x35, 0x1C,
           0x37, 0x46, 0x2A, 0x36, 0x5B)
PAD = (0x47, 0x48, 0x49, 0x4B, 0x4C, 0x4D, 0x4F, 0x50, 0x51, 0x52, 0x53, 0x37, 0x4A, 0x4E)
FLAGS = (0x0001, 0x0002, 0x0004, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080, 0x0100, 0x0200, 0x0400,
         0x0800, 0x1000, 0x2000)


def key_codes(r, held):
    """The bytes of one thing a player does."""
    kind = r.random()
    if kind < 0.30:                                     # press, or repeat a held key
        code = r.choice(held) if held and r.random() < 0.3 else r.choice(
            ((r.choice(MODIFIERS),), (r.randrange(1, 0x59),), (r.choice(PAD),),
             (0xE0, r.choice(E0_KEYS))))
        if code not in held:
            held.append(code)
        return code
    if kind < 0.62 and held:                            # let go
        code = held.pop(r.randrange(len(held)))
        return code[:-1] + (code[-1] | 0x80,)
    if kind < 0.66:
        return 0xE1, 0x1D, 0x45, 0xE1, 0x9D, 0xC5       # Pause
    if kind < 0.70:
        return r.choice(((0xFA,), (0x7A,), (0xE1,), (0xE0,), (0xE0, 0x2A), (0xE0, 0xAA)))
    if kind < 0.73:                                     # Ctrl+Alt+Delete and others
        return (0x1D, 0x38) + r.choice(((0x53,), (0xE0, 0x53), (0x0C,), (0x4E,), (0x4A,))) + (
            0x9D, 0xB8)
    if kind < 0.76:                                     # Alt or Ctrl with a key
        a = r.choice((0x1D, 0x38))
        return a, r.choice((0x1F, 0x32, 0x2E, 0x0F, 0x01, 0x45, 0x46)), a | 0x80
    return r.randrange(256),


def acceptable(key, released):
    return (key & 0xFF) not in FILTERED and (key & 0xFF) < 0x7A and (
        released or not key & 0x0800)


def can_read(p, name):
    """Whether a waiting read ends without a new event."""
    s, replay = p.state, p.get('recording_mode') == REPLAY
    if name == 'input_event_raw':
        return replay or s.read_index != s.write_index
    released = name == 'input_event_read'
    if replay:
        return acceptable(p.get('replay_key'), released) and (
            not released or s.read_index != s.write_index)
    at = s.read_index
    while at != s.write_index:
        key = s.ring[at >> 1]
        if acceptable(key, released):
            return True
        at = at + (6 if 0x41 <= key & 0xFF <= 0x44 else 2) & 0xFF
        if (at - s.read_index & 0xFF) > (s.write_index - s.read_index & 0xFF):
            return False
    return False


def can_poll(p, name):
    """A poll in a replay may go round old words for ever: not then."""
    s = p.state
    if p.get('recording_mode') != REPLAY:
        # Nor may the read offset jump over the write offset.
        at, left = s.read_index, s.write_index - s.read_index & 0xFF
        while left > 0:
            key = s.ring[at >> 1]
            step = 6 if name == 'input_ascii_poll' and 0x41 <= key & 0xFF <= 0x44 else 2
            at, left = at + step & 0xFF, left - step
        return left == 0
    at = s.read_index + 2 & 0xFF
    for _ in range(200):
        key = s.ring[at >> 1]
        if key == 0 or acceptable(key, name != 'input_ascii_poll') and key & 0xFF:
            return True
        at = at + (6 if name == 'input_ascii_poll' and 0x41 <= key & 0xFF <= 0x44 else 2) & 0xFF
    return False


def reader(p, r):
    """One call of the program's side."""
    name = r.choice(('input_ascii_poll', 'input_key_poll', 'input_ready', 'input_key_read',
                     'input_event_read', 'input_event_raw', 'input_key_down', 'input_key_down',
                     'input_queue_reset', 'input_flags_add', 'input_flags_remove'))
    if name.startswith('input_flags'):
        if r.random() < 0.7:
            return name
        p.call(name, r.choice(FLAGS))
    elif name == 'input_key_down':
        p.call(name, r.choice((0x41, 0x42, 0x2D, r.randrange(256), r.randrange(0x10000))))
    elif name == 'input_queue_reset':
        if r.random() < 0.15:
            p.call(name, value=False)
    elif name.endswith('_poll'):
        if can_poll(p, name):
            p.call(name)
    elif name == 'input_ready' or can_read(p, name):
        p.call(name)
    return name


def start(p, r, mode=OFF):
    """A fresh queue and option bits like those of the program, or any."""
    p.set('input_flags', r.choice((0x0011, 0x0211, 0x0210, 0x3210, 0x3211, 0x1213, 0x0A11,
                                   0x0004, 0x0084, r.randrange(0x4000))))
    p.set_code('ring', bytes(256))
    p.set_code('down_bits', bytes(32))
    at = r.randrange(128) * 2
    p.set_code('read_index', struct.pack('<H', at))
    p.set_code('write_index', struct.pack('<H', at))
    p.set_code('extended_prefix', b'\0')
    p.set_code('pause_prefix', b'\0')
    p.set_bios(r.randrange(256) & 0x70 | r.choice((0, 0, r.randrange(16))), r.randrange(256),
               r.choice((0x10, 0x10, 0, r.randrange(256))))
    p.set('mouse_x', r.randrange(320))
    p.set('mouse_y', r.randrange(200))
    p.set('mouse_buttons', 0)
    p.set('mouse_disabled', r.random() < 0.3)
    p.set('mouse_hide_depth', r.choice((0, 0, 1, 2)))
    p.set('recording_mode', mode)
    p.set('recording_file', 5 if mode else -1)
    p.set('replay_empty', 0)
    p.set('recording_ticks', r.randrange(100))
    p.set('file_activity', 0)
    p.set_escape(r.random() < 0.3)


def scan_codes(mutation, quick):
    """Interrupt 9 with the readers in between."""
    p = Pair(11, mutation)
    r = p.random
    # Every byte once behind nothing, E0h and E1h, for four sets of options.
    for flags in (0x0011, 0x3212, 0x0884, 0x0100):
        for prefix in ((), (0xE0,), (0xE1,)):
            start(p, r)
            p.set('input_flags', flags)
            for code in range(256):
                for byte in prefix + (code,):
                    p.scancode(byte)
                p.call('input_queue_reset', value=False)
    # The key words with an option bit of their own, for each bit.
    combinations = [(0xE0, 0x37), (0x46,), (0x1D, 0x45), (0x1D, 0x46), (0x1D, 0x1F), (0x1D, 0x2E),
                    (0x1D, 0x2A, 0x2E), (0x1D, 0x01), (0x38, 0x0F), (0x38, 0x01),
                    (0x1D, 0x38, 0x0C), (0x1D, 0x38, 0x36, 0x0D), (0x1D, 0x38, 0x4A),
                    (0x1D, 0x38, 0x4E), (0x1D, 0x38, 0x53), (0x1D, 0x38, 0xE0, 0x53)]
    for flags in (0,) + FLAGS:
        for keyboard in (0, 0x10):
            for combination in combinations:
                start(p, r)
                p.set('input_flags', flags)
                p.set_bios(0, 0, keyboard)
                for code in combination:
                    p.scancode(code)
    codes = 0
    for _ in range(12 if quick else 260):
        start(p, r)
        held, read_rate = [], r.choice((0.0, 0.1, 0.4, 0.8))    # 0: the queue fills up
        for _ in range(120):
            for code in key_codes(r, held):
                p.scancode(code)
                codes += 1
            if r.random() < 0.02:
                p.set('mouse_lock', r.randrange(2))
            while r.random() < read_rate:
                reader(p, r)
    p.set('mouse_lock', 0)
    return 'interrupt 9 with the read routines: %d codes in random runs, %d comparisons' % (
        codes, p.steps)


def events(mutation, quick):
    """input_event_helper with any word, also with a full queue."""
    p = Pair(12, mutation)
    r = p.random
    # The keypad as the mouse: every key, modifier and side of the screen.
    for x, y in ((0, 0), (319, 199), (160, 100), (10, 190)):
        for lock in (0, 1):
            start(p, r)
            p.set('mouse_disabled', 0)
            p.set('mouse_lock', lock)
            for high in (0, 1, 2, 3, 4, 8, 9):
                for number in list(range(0x5B, 0x6D)) + [0x2B, 0x3D]:
                    p.set('input_flags', 0x3000 if number & 1 else 0x1000)
                    p.set('mouse_x', x)
                    p.set('mouse_y', y)
                    p.set('mouse_hide_depth', 0)
                    p.call('input_event_helper', high << 8 | number, value=False)
                    p.call('input_queue_reset', value=False)
    p.set('mouse_lock', 0)
    for _ in range(20 if quick else 250):
        start(p, r)
        for _ in range(100):
            number = r.choice((0x2D, 0x41, 0x42, 0x43, 0x7F, 0, 0x2B, 0x3D, 0x6C,
                               r.randrange(0x5B, 0x69), r.randrange(0x5B, 0x69),
                               r.randrange(256)))
            key = number | r.choice((0, 0, 0x100, 0x200, 0x300, 0x400, 0x800, 0x900,
                                     r.randrange(256) << 8))
            if r.random() < 0.1:
                p.set('mouse_x', r.choice((0, 1, 15, 16, 303, 304, 318, 319, 0x7FFF, 0x8000)))
                p.set('mouse_y', r.choice((0, 1, 15, 16, 183, 184, 198, 199, 0x7FF8, 0xFFFF)))
            p.call('input_event_helper', key, value=False)
            if r.random() < 0.25:
                reader(p, r)
    return 'input_event_helper: %d comparisons' % p.steps


def recording(mutation, quick):
    """The same while the input is recorded to a file."""
    p = Pair(13, mutation)
    r = p.random
    for _ in range(8 if quick else 80):
        start(p, r, RECORD)
        held = []
        for _ in range(100):
            p.set('recording_ticks', r.randrange(0x10000))
            p.set('file_activity', r.random() < 0.1)
            if r.random() < 0.5:
                for code in key_codes(r, held):
                    p.scancode(code)
            else:
                p.call('input_event_helper', r.choice((0x2D, 0x41, 0x841, 0x42, 0x842, 0x7D)),
                       value=False)
            if r.random() < 0.4:
                reader(p, r)
    return 'recording: %d comparisons' % p.steps


def replay(mutation, quick):
    """Reading a recording back, to its end or to a cut in a record."""
    p = Pair(14, mutation)
    r = p.random
    ended = 0
    for _ in range(25 if quick else 400):
        start(p, r, REPLAY)
        data = b''
        for _ in range(r.randrange(40)):
            key = r.choice((0x2D, 0x41, 0x841, 0x42, 0x842, 0x43, 0x44, 0x843, 0x20, 0x820, 0x11F,
                            0x2C, 0x80, r.randrange(0x1000)))
            data += struct.pack('<HH', key, r.randrange(4))
            if key & 0xFF == 0x2D or 0x41 <= key & 0xFF <= 0x44:
                data += struct.pack('<HH', r.randrange(320), r.randrange(200))
        if r.random() < 0.3:
            data = data[:r.randrange(len(data) + 1)]
        p.set_file(data)
        for name in ('replay_key', 'replay_x', 'replay_y'):
            p.set(name, r.choice((0x2D, 0x41, 0x842, 0x20)) if name == 'replay_key'
                  else r.randrange(200))
        p.set('replay_delay', r.randrange(4))
        p.set('recording_ticks', 0)
        for _ in range(80):
            p.set('recording_ticks', p.get('recording_ticks') + r.randrange(4))
            reader(p, r)
            if r.random() < 0.1:
                p.scancode(r.randrange(256))
        ended += p.get('replay_empty')
    return 'replay: %d recordings, %d read to their end, %d comparisons' % (
        80 if quick else 400, ended, p.steps)


def translation(mutation, quick):
    """input_translate for every word, with and without Num Lock."""
    p = Pair(15, mutation)
    original, ours = p.m, p.so.input_translate
    ours.restype = C.c_uint16
    highs = range(16 if quick else 256)
    count = 0
    for toggles in range(4):
        p.set_code('cached_toggles', struct.pack('<H', toggles))
        for high in highs:
            for low in range(256):
                key = high << 8 | low
                a, b = original.call('_input_translate', key)[0], ours(C.c_uint16(key))
                count += 1
                if a != b:
                    raise Difference('translate %04X, locks %d: original %04X, C %04X' % (
                        key, toggles, a, b))
        p.compare('translation')
    return 'input_translate: %d calls, every word with each state of the locks' % count


def modifiers(mutation, quick):
    """input_modifiers_ax (AX = key word) and input_key_down, any down bits."""
    p = Pair(16, mutation)
    r = p.random
    p.so.input_modifiers_ax.restype = C.c_uint16
    hits = 0
    for _ in range(600 if quick else 8000):
        start(p, r)
        bits = bytearray(r.choice((255, r.randrange(256))) for _ in range(32))
        bits[5] = r.choice((0, 0x10))
        bits[7] = r.choice((0, 0, r.randrange(256)))
        bits[8] &= r.choice((0xFE, 0xFF))
        p.set_code('down_bits', bits)
        p.set_code('toggle_flags', struct.pack('<H', r.randrange(4)))
        key = r.randrange(256) | r.randrange(8) << 8
        a = p.m.call('_input_modifiers_ax', regs={'ax': key})[0]
        b = p.so.input_modifiers_ax(C.c_uint16(key))
        hits += a != 0
        if a != b:
            raise Difference('input_modifiers_ax(%04X): original %04X, C %04X' % (key, a, b))
        p.compare('input_modifiers_ax')
        p.call('input_key_down', r.randrange(0x10000))
    return 'input_modifiers_ax, input_key_down: %d comparisons, %d nonzero' % (p.steps, hits)


def begin_end(mutation, quick):
    """input_initialize and input_shutdown, for BIOS bytes of any kind."""
    p = Pair(17, mutation)
    r, m = p.random, p.m
    old9, old23 = p.old_handler, (0x1234, 0x5678)
    for _ in range(300 if quick else 3000):
        start(p, r)
        p.set_code('down_bits', bytes(r.randrange(256) for _ in range(32)))
        p.set_code('toggle_flags', struct.pack('<H', r.randrange(4)))
        p.set_bios(*(r.randrange(256) for _ in range(3)))
        p.vectors = {9: (old9[1], old9[0]), 0x23: (old23[1], old23[0])}
        p.state.installed = 0
        p.call('input_initialize', value=False)
        ours = {n: m.symbol(s)[::-1] for n, s in ((9, '_input_irq9'), (0x23, '_input_ctrl_c'))}
        if p.vectors != ours or p.state.installed != 1:
            raise Difference('input_initialize: vectors %s' % p.vectors)
        p.scancode(r.randrange(256))
        p.call('input_shutdown', value=False)
        if p.vectors != {9: old9[::-1], 0x23: old23[::-1]} or p.state.installed != 0:
            raise Difference('input_shutdown: vectors %s' % p.vectors)
        # Without the handler nothing happens here.
        p.so.dos_keyboard_scancode(C.c_uint8(r.randrange(256)))
        p.compare('a byte after input_shutdown')
        p.state.installed = 1
    return 'input_initialize, input_shutdown: %d comparisons' % p.steps


def waiting(mutation, quick):
    """The three reads that wait: the C gets its scan codes from
    host_service() in the wait, the original has them before the call."""
    p = Pair(18, mutation)
    r = p.random
    hook_type = C.CFUNCTYPE(None)
    services = C.c_int.in_dll(p.so, 'test_services')
    waits = 0
    for _ in range(40 if quick else 600):
        name = r.choice(('input_key_read', 'input_event_read', 'input_event_raw'))
        start(p, r)
        p.set_escape(False)
        codes = [0x2A, 0x1E, 0x9E, 0xAA] + [r.randrange(1, 0x59) for _ in range(3)] + [0x1F]
        r.shuffle(codes)
        # No lock key: the BIOS bytes stay.
        codes = [c for c in codes if c & 0x7F not in (0x3A, 0x45, 0x46)]
        flags = p.get('input_flags') & ~0x1000 & 0xFFFF
        p.set('input_flags', flags)
        p.set_bios(0, 0, 0x10)
        pending = [0] * r.randrange(4) + codes
        fed = []

        def feed():
            if pending:
                code = pending.pop(0)
                if code:
                    fed.append(code)
                    p.so.dos_keyboard_scancode(C.c_uint8(code))
            elif len(fed) > 200:
                raise RuntimeError('the wait does not end')
            else:
                fed.append(0x20)
                p.so.dos_keyboard_scancode(C.c_uint8(0x20))
                p.so.dos_keyboard_scancode(C.c_uint8(0xA0))
                fed.append(0xA0)
        hook = hook_type(feed)
        C.c_void_p.in_dll(p.so, 'test_host_hook').value = C.cast(hook, C.c_void_p).value
        before = services.value
        ours = getattr(p.so, name)() & 0xFFFF
        waits += services.value - before
        C.c_void_p.in_dll(p.so, 'test_host_hook').value = None
        for code in fed:
            p.port60 = code
            p.m.call(p.irq)
        original = p.m.call('_' + name)[0]
        if original != ours:
            raise Difference('%s after %s: original %04X, C %04X' % (
                name, bytes(fed).hex(), original, ours))
        p.set_bios(0, 0, 0x10)
        p.compare(name + ' with a wait')
    return 'waiting in the three reads: %d comparisons, %d calls of host_service' % (
        p.steps, waits)


CHECKS = [scan_codes, events, recording, replay, translation, modifiers, begin_end, waiting]

MUTATIONS = [('keyboard', a, b) for a, b in (
    ('0x62, 0x67, 0x63, 0x68, 0x7f, 0x7f, 0x7f, 0x7a, /* 50',
     '0x62, 0x67, 0x63, 0x69, 0x7f, 0x7f, 0x7f, 0x7a, /* 50'),
    ('if (code < 16) return letter_keys[code];', 'if (code < 16) return KEY_UNKNOWN;'),
    ('if (code == 0xe1) in.pause_prefix = 3;', 'if (code == 0xe1) in.pause_prefix = 2;'),
    ('if (i >= ENHANCED_KEYS - 1) return;', 'if (i >= ENHANCED_KEYS) return;'),
    ('for (int i = 0; i < SPECIAL_KEYS - 1; ++i)', 'for (int i = 0; i < SPECIAL_KEYS; ++i)'),
    ('if (next == in.read_index) return false;',
     'if (((next + 2) & RING_MASK) == in.read_index) return false;'),
    ('if (number == KEY_NONE || number == KEY_UNKNOWN) {', 'if (number == KEY_NONE) {'),
    ('!(in.cached_flags & INPUT_REPEATS))', '(in.cached_flags & INPUT_REPEATS))'),
    ('{-1, 0, 1, -16, 0, 16}', '{-1, 0, 1, -16, 0, 15}'),
    ('{8, 2, 8, 6, 4, 3, 8, 5,', '{8, 2, 8, 6, 4, 3, 8, 7,'),
    ('to_x > SCREEN_X_MAX ? SCREEN_X_MAX : to_x', 'to_x'),
    ('if (mouse_lock == 0) {', 'if (mouse_lock != 7) {'),
    ('low(key) != KEY_SCROLL_LOCK', 'low(key) != KEY_UNKNOWN'),
    ('file_activity != 0) return;', 'file_activity == 9) return;'),
    ('(is_button(low(key)) ? 6 : 2)', '2'),
    ('low(key) != 0 && low(key) < KEY_F11)\n            break;', 'low(key) < KEY_F11)\n'
     '            break;'),
    ('if (low(key) <= KEY_MOUSE_RIGHT) {', 'if (low(key) <= KEY_BUTTON_LAST) {'),
    ('if (recording_mode != RECORDING_REPLAY) in.read_index = at;', 'in.read_index = at;'),
    ('recording_ticks >= (uint16_t)replay_delay', 'recording_ticks > (uint16_t)replay_delay'),
    ('if (number <= 2) {', 'if (number <= 1) {'),
    ('0x36, 0x39, 0x06, 0x0e, 0xb8,', '0x36, 0x39, 0x06, 0x0e, 0xb9,'),
    ('result = number + 0x85;', 'result = number + 0x84;'),
    ('? 0xa2', '? 0xa3'),
    ('held |= dos_memory[BIOS_KEYS_HELD] << 2 & 0x0c;',
     'held |= dos_memory[BIOS_KEYS_HELD] << 2 & 0x04;'),
    ('return held == (key & 0xff00) ? held | 0xff : 0;', 'return held ? held | 0xff : 0;'),
    ('return (int16_t)(key & 0xff);', 'return (int16_t)key;'),
    ('if (input_flags & INPUT_RELEASES)\n', 'if (flags & INPUT_RELEASES)\n'),
)]

if __name__ == '__main__':
    run(CHECKS, MUTATIONS, __file__)
