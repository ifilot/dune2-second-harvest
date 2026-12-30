/* The keyboard and the input queue: scan codes become key words, the
 * queue of key and mouse button events, the routines that read it, the
 * translation of a key into a character, moving the pointer with the
 * keypad, and the recording and replay of input.
 *
 * Replaces src/dune2/engine/input/keyboard.asm (segment 2814, row 85). The
 * head of that file explains the key word, the key numbers and the option
 * bits; the DEFECT and ORIGINAL marks here are those of that file.
 *
 * What DOS did and this file does instead
 *   interrupt 9          dos_keyboard_scancode, called by the machine layer
 *                        from host_service()
 *   the two vectors      a flag: before input_initialize and after
 *                        input_shutdown a byte is not looked at here
 *   the BIOS handler,    the machine layer, for every byte, after
 *   which got some       dos_keyboard_scancode has returned: it keeps the
 *   bytes afterwards     locks and held keys at 40:17h, 18h, 96h, which are
 *                        read here and never written
 *   ports 61h and 20h    told the keyboard and the interrupt controller
 *                        that the byte was taken; nothing is left to tell
 *   interrupt 23h        kept Ctrl+C from ending the program; the host
 *                        sends none
 *   cli, sti             nothing interrupts
 *   waiting              host_service() in the loop
 * The routines that only look (poll, ready, down, queue_reset) call
 * host_service() too, so that a loop of the program around them sees new
 * events.
 */
#include <stdbool.h>
#include <stddef.h>

#include "../../dos.h"
#include "keyboard.h"
#include "mouse.h"

/* The option bits (input_flags). */
enum {
    INPUT_REPEATS = 0x0001,
    INPUT_ENHANCED_KEYS = 0x0002,
    INPUT_KEYS_TO_BIOS = 0x0004,
    INPUT_PASS_CTRL_ALT = 0x0010,
    INPUT_PASS_PAUSE = 0x0080,
    INPUT_KEYPAD_CURSOR = 0x0200,
    INPUT_RELEASES = 0x0800,
    INPUT_ENTER_CLICKS = 0x2000
};

enum { TOGGLE_CAPS = 1, TOGGLE_NUM = 2 };

/* The bits of down_bits that are tested by name: byte and mask. */
enum {
    BYTE_LEFT_SHIFT = 5, DOWN_LEFT_SHIFT = 0x10,
    BYTE_CTRL_ALT = 7, DOWN_RIGHT_SHIFT = 0x02, DOWN_LEFT_CTRL = 0x04,
    DOWN_RIGHT_ALT = 0x40, DOWN_ANY_ALT = 0x50,
    BYTE_RIGHT_CTRL = 8, DOWN_RIGHT_CTRL = 0x01
};

enum {
    RING_MASK = 0xff,
    ENHANCED_KEYS = 16,
    SPECIAL_KEYS = 17,
    SCREEN_X_MAX = 319,
    SCREEN_Y_MAX = 199
};

/* The BIOS variables of the keyboard, in dos_memory, and their bits. */
enum {
    BIOS_SHIFT_STATE = 0x417, BIOS_KEYS_HELD = 0x418,
    BIOS_KEYBOARD_STATE = 0x496,
    BIOS_CAPS_ON = 0x40, BIOS_NUM_ON = 0x20, BIOS_LEFT_SHIFT = 0x02,
    BIOS_RIGHT_SHIFT = 0x01,
    BIOS_ENHANCED = 0x10, BIOS_RIGHT_ALT = 0x08, BIOS_RIGHT_CTRL = 0x04,
    BIOS_AFTER_E0 = 0x02, BIOS_AFTER_E1 = 0x01
};

int16_t effects_enabled = 1;            /* [DS:671A] 0: no sound effects */
int16_t music_enabled = 1;              /* [DS:671C] 0: no music */
uint16_t input_flags = INPUT_REPEATS | INPUT_PASS_CTRL_ALT; /* [DS:671E] */
char recording_mode = RECORDING_OFF;    /* [DS:6720] */
int16_t recording_file = -1;            /* [DS:6721] -1: none */
int16_t replay_key = 0;                 /* [DS:6723] last key word taken, or
                                         * the next one of the replay */
int16_t replay_delay = 0;               /* [DS:6725] ticks before it */
int16_t replay_x = 0;                   /* [DS:6727] pointer of that event */
int16_t replay_y = 0;                   /* [DS:6729] */
int16_t replay_empty = 0;               /* [DS:672B] 1: the replay ended */

InputState input_state;
#define in input_state

/* [2814:0006] Pixels the pointer goes for one press of a keypad key, by
 * direction -1, 0, 1: plain, then with Shift. */
static const int8_t motion_scale[6] = {-1, 0, 1, -16, 0, 16};

/* [2814:000C] Where Ctrl with a keypad key puts the pointer: x and y, the
 * eight directions clockwise from up, then the centre. initialize_game
 * writes its own nine points over these. */
int16_t input_jump_points[18] = {160, 0, 319, 0, 319, 69, 319, 137, 160, 137,
                                 0, 137, 0, 69, 0, 0, 160, 69};

/* [2814:0038] Key words that go to the BIOS as well when an option bit is
 * set, and the bits. DEFECT: the last one is never found. */
static const uint16_t special_keys[SPECIAL_KEYS] = {
    0x0220, 0x0320, 0x060c, 0x070d, 0x066a, 0x0669, 0x0230, 0x0330, 0x007d,
    0x017d, 0x025a, 0x035a, 0x0200, 0x0410, 0x046e, 0x026e, 0x007c};
static const uint16_t special_masks[SPECIAL_KEYS] = {
    0x0008, 0x0008, 0x0010, 0x0010, 0x0010, 0x0010, 0x0020, 0x0020, 0x0040,
    0x0040, 0x0080, 0x0080, 0x0100, 0x0400, 0x0400, 0x0400, 0x0100};

/* [2814:0080] The keys only an enhanced keyboard has: the scan code behind
 * E0h, the key number, and the key of the older keyboard in the same role.
 * DEFECT: the last column (Ctrl+Break) is never found. */
static const uint8_t extended_scans[ENHANCED_KEYS] = {
    0x38, 0x1d, 0x52, 0x53, 0x4b, 0x47, 0x4f, 0x48,
    0x50, 0x49, 0x51, 0x4d, 0x35, 0x1c, 0x37, 0x46};
static const uint8_t enhanced_numbers[ENHANCED_KEYS] = {
    0x3e, 0x40, 0x4b, 0x4c, 0x4f, 0x50, 0x51, 0x53,
    0x54, 0x55, 0x56, 0x59, 0x5f, 0x6c, 0x7c, 0x00};
static const uint8_t original_numbers[ENHANCED_KEYS] = {
    0x3c, 0x3a, 0x63, 0x68, 0x5c, 0x5b, 0x5d, 0x60,
    0x62, 0x65, 0x67, 0x66, 0x37, 0x2b, 0x7c, 0x00};

/* [2814:01BB] Scan code to key number, 00h..58h. */
static const uint8_t scan_to_key[0x59] = {
    0x7f, 0x6e, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, /* 00: -, Escape, 1..6 */
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0f, 0x10, /* 08: 7..0 - = Bksp Tab */
    0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, /* 10: q..i */
    0x19, 0x1a, 0x1b, 0x1c, 0x2b, 0x3a, 0x1f, 0x20, /* 18: o p [ ] Ent Ctl a s */
    0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, /* 20: d..l ; */
    0x29, 0x01, 0x2c, 0x1d, 0x2e, 0x2f, 0x30, 0x31, /* 28: ' ` Shift \ z..v */
    0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x39, 0x64, /* 30: b..m , . / Shf pad* */
    0x3c, 0x3d, 0x1e, 0x70, 0x71, 0x72, 0x73, 0x74, /* 38: Alt Spc Caps F1..F5 */
    0x75, 0x76, 0x77, 0x78, 0x79, 0x5a, 0x7d, 0x5b, /* 40: F6..F10 Num Scrl 7 */
    0x60, 0x65, 0x69, 0x5c, 0x61, 0x66, 0x6a, 0x5d, /* 48: 8 9 - 4 5 6 + 1 */
    0x62, 0x67, 0x63, 0x68, 0x7f, 0x7f, 0x7f, 0x7a, /* 50: 2 3 0 . F11 */
    0x7b};                                          /* 58: F12 */

/* [2814:0214] One bit for each key number: the letters, for which Caps
 * Lock reverses Shift; [2814:0224] the digits and the point of the keypad,
 * for which Num Lock does. */
static const uint8_t letter_keys[16] = {0x00, 0x00, 0xfe, 0x87, 0xff, 0xc0,
                                        0x1f, 0x00};
static const uint8_t numlock_keys[16] = {[11] = 0x38, [12] = 0xef,
                                         [13] = 0x01};

/* [2814:0262] Keys that are not events of their own: the locks, Shift,
 * Ctrl, Alt and the answer byte of the keyboard (80h). */
static bool is_filtered(uint8_t number)
{
    switch (number) {
    case 0x1e: case 0x2c: case 0x39: case 0x3a: case 0x3c:
    case 0x3e: case 0x40: case 0x5a: case KEY_ACKNOWLEDGE:
        return true;
    }
    return false;
}

/* [2814:034C] Characters by key number 00h..3Dh, and with Shift. The
 * tables for Caps Lock (03C8, 0406) were never read. */
static const char ascii_plain[0x3e + 1] =
    "\0`1234567890-=\0\b\tqwertyuiop[]\\\0asdfghjkl;'\0\r\0-zxcvbnm,./"
    "\0\0\0\0\0 ";
static const char ascii_shift[0x3e + 1] =
    "\0~!@#$%^&*()_+\0\b\tQWERTYUIOP{}|\0ASDFGHJKL:\"\0\r\0-ZXCVBNM<>?"
    "\0\0\0\0\0 ";

/* [2814:0444] Keys 4Bh..6Dh as cursor keys: 256 minus the BIOS code, or
 * the sign of the key. */
static const uint8_t keypad_navigation[0x23] = {
    0xae, 0xad, 0x00, 0x00, 0xb5, 0xb9, 0xb1, 0x00,
    0xb8, 0xb0, 0xb7, 0xaf, 0x00, 0x00, 0xb3, 0x00,
    0xb9, 0xb5, 0xb1, 0x00, 0x2f, 0xb8, 0xb4, 0xb0,
    0xae, 0x2a, 0xb7, 0xb3, 0xaf, 0xad, 0x2d, 0x2b,
    0x00, 0x0d, 0x00};

/* [2814:0467] Keys 5Ah..6Dh with Num Lock on. */
static const uint8_t keypad_numeric[0x14] = {
    0x00, 0x37, 0x34, 0x31, 0x00, 0x2f, 0x38, 0x35, 0x32, 0x30,
    0x2a, 0x39, 0x36, 0x33, 0x2e, 0x2d, 0x2b, 0x00, 0x0d, 0x00};

/* [2814:0558] What keys 4Bh..59h get with Num Lock on. DEFECT: the index
 * into keypad_numeric wraps there and reads the program itself, these 15
 * bytes of input_replay_advance. */
static const uint8_t keypad_wrapped[15] = {
    0x36, 0x39, 0x06, 0x0e, 0xb8, 0x3d, 0x06, 0x50,
    0xff, 0x36, 0x21, 0x67, 0x9a, 0xf6, 0x0a};

static uint8_t low(uint16_t key) { return (uint8_t)key; }

/* The key number for a plain scan code 00h..7Fh. ORIGINAL: a code above
 * 58h is not refused; it reads the three tables behind. */
static uint8_t key_of_scan(unsigned code)
{
    if (code < sizeof scan_to_key) return scan_to_key[code];
    code -= sizeof scan_to_key;
    if (code < 16) return letter_keys[code];
    if (code < 32) return numlock_keys[code - 16];
    return in.down_bits[code - 32];
}

/* [2814:026E] The character of a key word in the low byte, the high byte
 * as it was. A key without a character gives 256 minus its BIOS code, or
 * its number with bit 7 set. A key let go, or a word with bit 8000h, gives
 * 0.
 * DEFECT: the original reads the option bits through the wrong segment, at
 * 2814:671E, bytes +0B and +0C of the row of HVEHICLE.VOC in the table of
 * files. Only INPUT_KEYPAD_CURSOR is tested, which is bit 1 of byte +0C,
 * the low byte of the place of that file in HARK.PAK: 0 at the start and
 * C4h when the archive has been opened, so the bit is always off. */
static uint16_t translate(uint16_t key)
{
    uint8_t number = low(key), result;

    if (key & (0x8000 | KEY_RELEASED)) return 0;
    in.cached_flags = 0;
    if (number == KEY_ESCAPE) {
        result = 0x1b;
    } else if (number < KEY_RIGHT_ALT) {
        result = (uint8_t)(key & KEY_SHIFT ? ascii_shift : ascii_plain)[number];
        if (key & KEY_CTRL && letter_keys[number >> 3] & 1 << (number & 7))
            result &= 0x1f;
    } else if (number >= KEY_INSERT && number < KEY_ESCAPE) {
        if (!(in.cached_toggles & TOGGLE_NUM))
            result = keypad_navigation[number - KEY_INSERT];
        else if (number < KEY_NUM_LOCK)
            result = keypad_wrapped[number - KEY_INSERT];
        else
            result = keypad_numeric[number - KEY_NUM_LOCK];
    } else if (number >= KEY_F1 && number <= KEY_F10) {
        result = key & KEY_ALT ? 0x98 : key & KEY_CTRL ? 0xa2
               : key & KEY_SHIFT ? 0xac : 0xc5;
        result -= number - KEY_F1;
    } else if (number >= KEY_MOUSE_LEFT && number < KEY_INSERT) {
        result = number + 0x85;
    } else {
        result = number | 0x80;
    }
    return (key & 0xff00) | result;
}

/* [2814:047B] The character of a key word. */
uint16_t input_translate(uint16_t key) { return translate(key); }

/* [2814:0486] A key only an enhanced keyboard has becomes the key of the
 * older one in the same role, unless INPUT_ENHANCED_KEYS is on. */
static uint16_t remap(uint16_t key)
{
    if (!(input_flags & INPUT_ENHANCED_KEYS))
        for (int i = 0; i < ENHANCED_KEYS - 1; ++i)
            if (enhanced_numbers[i] == low(key))
                return (key & 0xff00) | original_numbers[i];
    return key;
}

/* [2814:04B1] Turn option bits on; returns all of them. When
 * INPUT_RELEASES is on afterwards all keys count as up. */
int16_t input_flags_add(int16_t flags)
{
    input_flags |= (uint16_t)flags;
    if (input_flags & INPUT_RELEASES)
        for (int i = 0; i < 16; ++i) in.down_bits[i] = 0;
    return (int16_t)input_flags;
}

/* [2814:04ED] Turn option bits off; returns the others. */
int16_t input_flags_remove(int16_t flags)
{
    input_flags &= (uint16_t)~flags;
    return (int16_t)input_flags;
}

/* Set or clear the down bit of a key. */
static void down_bit_set(unsigned number, bool down)
{
    uint8_t bit = (uint8_t)(1 << (number & 7));

    if (down) in.down_bits[number >> 3] |= bit;
    else in.down_bits[number >> 3] &= (uint8_t)~bit;
}

/* [2814:0536] In a replay (mode is what the caller sees as
 * recording_mode): read the next record and carry out its side effects:
 * the down bit, for a button the held buttons, for a button or KEY_NONE
 * the place of the pointer. At the end of the recording, or when it cannot
 * be read, the replay is stopped. */
static void replay_advance(char mode)
{
    uint16_t key;
    uint8_t number;

    if (mode != RECORDING_REPLAY) return;
    if ((uint16_t)file_read(recording_file, in.replay_record, 4) == 0)
        goto ended;
    replay_delay = in.replay_record[1];
    replay_key = in.replay_record[0];
    key = (uint16_t)replay_key;
    number = low(key);
    if (number != KEY_NONE) {
        down_bit_set(number, !(key & KEY_RELEASED));
        if (number < KEY_MOUSE_LEFT || number > KEY_BUTTON_LAST) goto done;

        /* 41h..43h also change the held buttons, bit 0 to 2. */
        number -= KEY_MOUSE_LEFT;
        if (number <= 2) {
            mouse_buttons &= (uint8_t)~(1 << number);
            if (!(key & KEY_RELEASED)) mouse_buttons |= (uint8_t)(1 << number);
        }
    }
    if ((uint16_t)file_read(recording_file, in.replay_record + 2, 4) == 0)
        goto ended;
    mouse_x = replay_x = in.replay_record[2];
    mouse_y = replay_y = in.replay_record[3];
    mouse_refresh();
done:
    recording_ticks = 0;
    return;
ended:
    replay_empty = 1;
    recording_control(RECORDING_OFF, NULL);
}

/* [2814:04FE] In a replay: put the next recorded key word at the place the
 * queue is read, or 0 while its time has not come or the recording has
 * ended, and return it. A recorded KEY_NONE is not given out: when its
 * time has come the next record is read and the result is 0. Outside a
 * replay it returns its argument (AX stayed as it was). */
static uint16_t replay_peek(uint16_t unchanged)
{
    uint16_t key = 0;

    if (recording_mode == RECORDING_OFF || recording_mode == RECORDING_RECORD)
        return unchanged;
    if (replay_empty == 0 && recording_ticks >= (uint16_t)replay_delay) {
        key = (uint16_t)replay_key;
        if (low(key) == KEY_NONE) {
            replay_advance(recording_mode);
            key = 0;
        }
    }
    in.ring[in.read_index >> 1] = key;
    return key;
}

/* Is there an event? In a replay always: replay_peek put one there. */
static bool queue_holds(void)
{
    return recording_mode == RECORDING_REPLAY || in.read_index != in.write_index;
}

static bool is_button(uint8_t number)
{
    return number >= KEY_MOUSE_LEFT && number <= KEY_BUTTON_LAST;
}

/* [2814:0645] The character of the next event, which stays in the queue,
 * or 0; it does not wait. Events without a character are taken out on the
 * way: Shift, Ctrl, Alt and the lock keys, everything let go, and the keys
 * from F11 on. A mouse button going down counts (C6h or C7h).
 * DEFECT: in a replay an event taken out here moves the read offset only;
 * the loop then looks at whatever old word is next in the ring. */
int16_t input_ascii_poll(void)
{
    uint16_t key = 0;

    host_service();
    replay_peek(0);
    while (queue_holds()) {
        key = in.ring[in.read_index >> 1];
        if (recording_mode == RECORDING_REPLAY && key == 0) break;
        if (!is_filtered(low(key)) && !(key & KEY_RELEASED) &&
            low(key) < KEY_F11)
            break;
        /* Out with it; a button has x and y behind it. */
        in.read_index = (in.read_index + (is_button(low(key)) ? 6 : 2)) &
                        RING_MASK;
        key = 0;
        host_service();
    }
    in.cached_toggles = in.toggle_flags;
    return (int16_t)(key ? translate(key) & 0xff : 0);
}

/* [2814:06C2] Like input_ascii_poll, but the high byte keeps the
 * modifiers, and a key or button let go is not taken out: it stays the
 * next event and gives 0. */
int16_t input_key_poll(void)
{
    uint16_t key = 0;

    host_service();
    replay_peek(0);
    while (queue_holds()) {
        key = in.ring[in.read_index >> 1];
        if (recording_mode == RECORDING_REPLAY && key == 0) break;
        if (!is_filtered(low(key)) && low(key) != 0 && low(key) < KEY_F11)
            break;
        in.read_index = (in.read_index + 2) & RING_MASK;
        key = 0;
        host_service();
    }
    in.cached_toggles = in.toggle_flags;
    return (int16_t)(key ? translate(key) : 0);
}

/* [2814:0731] Nonzero when the queue holds an event; in a replay the next
 * key word if its time has come. Takes nothing out. */
int16_t input_ready(void)
{
    host_service();
    return (int16_t)replay_peek(in.read_index ^ in.write_index);
}

/* [2814:0741] Empties the queue. The down bits stay. The host's waiting
 * events are fetched first: in DOS they would have been in the queue. */
void input_queue_reset(void)
{
    host_service();
    in.write_index = in.read_index;
}

/* The next word of the queue at *at, or in a replay the one given. */
static int16_t consume_word(uint16_t *at, int16_t recorded)
{
    int16_t word = (int16_t)in.ring[*at >> 1];

    *at = (*at + 2) & RING_MASK;
    return recording_mode == RECORDING_REPLAY ? recorded : word;
}

/* [2814:074F] Take one event out of the queue and return its key word; in
 * a replay that of the recording (the queue is left alone). The key word
 * is kept in replay_key; the position that comes with a button goes to
 * replay_x and _y, for the left and right button to mouse_click_x and _y
 * too. */
static uint16_t consume(void)
{
    uint16_t at = in.read_index;
    uint16_t key;

    replay_key = consume_word(&at, replay_key);
    key = (uint16_t)replay_key;
    if (is_button(low(key))) {
        replay_x = consume_word(&at, replay_x);
        replay_y = consume_word(&at, replay_y);
        if (low(key) <= KEY_MOUSE_RIGHT) {
            mouse_click_x = replay_x;
            mouse_click_y = replay_y;
        }
    }
    if (recording_mode != RECORDING_REPLAY) in.read_index = at;
    return key;
}

/* [2814:07FC] Wait for a key and take it out of the queue: its character.
 * Passes over what input_ascii_poll passes over; a mouse button going down
 * ends the wait as well.
 * DEFECT: in a replay the wait does not read on, so a recorded key it
 * passes over comes back for ever. */
int16_t input_key_read(void)
{
    uint16_t key;

    for (;; host_service()) {
        if (!queue_holds()) continue;
        key = consume();
        in.cached_toggles = in.toggle_flags;
        if (!is_filtered(low(key)) && !(key & KEY_RELEASED) &&
            low(key) < KEY_F11)
            break;
    }
    key = translate(key);
    replay_advance(recording_mode);
    return (int16_t)(key & 0xff);
}

/* [2814:084D] Like input_key_read, but the high byte keeps the modifiers,
 * and a key or button let go ends the wait with 0.
 * DEFECT: recording_mode is read through the wrong segment, at 2814:6720
 * (byte +0D of the row of HVEHICLE.VOC in the table of files: 0, or 74h
 * when HARK.PAK has been opened; never RECORDING_REPLAY). So neither the
 * wait nor the step to the next record takes notice of a replay. */
int16_t input_event_read(void)
{
    uint16_t key;

    for (;; host_service()) {
        if (in.read_index == in.write_index) continue;
        key = consume();
        in.cached_toggles = in.toggle_flags;
        if (!is_filtered(low(key)) && low(key) < KEY_F11) break;
    }
    return (int16_t)translate(key);
}

/* [2814:0899] Wait for an event of any kind and take it out of the queue;
 * returns the key word as it is. */
int16_t input_event_raw(void)
{
    uint16_t key;

    while (!queue_holds()) host_service();
    key = consume();
    replay_advance(recording_mode);
    return (int16_t)key;
}

/* [2814:08B7] Nonzero (one bit) while the key or mouse button of that
 * number is held down. A key of the enhanced keyboard is asked for as the
 * older key in its role, unless INPUT_ENHANCED_KEYS is on. The high byte
 * is ignored. */
int16_t input_key_down(int16_t key)
{
    uint8_t number;

    host_service();
    replay_peek(0);
    number = low(remap((uint16_t)key));
    return in.down_bits[number >> 3] & 1 << (number & 7);
}

/* The Shift, Ctrl and Alt keys held, as the high byte of a key word. */
static uint16_t modifiers_held(void)
{
    uint16_t held = 0;

    if (in.down_bits[BYTE_CTRL_ALT] & DOWN_LEFT_CTRL ||
        in.down_bits[BYTE_RIGHT_CTRL] & DOWN_RIGHT_CTRL)
        held |= KEY_CTRL;
    if (in.down_bits[BYTE_CTRL_ALT] & DOWN_ANY_ALT) held |= KEY_ALT;
    if (in.down_bits[BYTE_LEFT_SHIFT] & DOWN_LEFT_SHIFT ||
        in.down_bits[BYTE_CTRL_ALT] & DOWN_RIGHT_SHIFT)
        held |= KEY_SHIFT;
    return held;
}

/* KEY_SHIFT when a lock that is on reverses Shift for this key: Caps Lock
 * for a letter, Num Lock for a digit of the keypad. */
static uint16_t locks_reverse(uint8_t letters, uint8_t digits, unsigned number)
{
    uint16_t reverse = 0;
    uint8_t bit = (uint8_t)(1 << (number & 7));

    if (in.toggle_flags & TOGGLE_CAPS && letters & bit) reverse ^= KEY_SHIFT;
    if (in.toggle_flags & TOGGLE_NUM && digits & bit) reverse ^= KEY_SHIFT;
    return reverse;
}

/* [2814:08E7] Nothing in the program calls it. Whether the key is held
 * down with just the Shift, Ctrl and Alt keys of the key word: these bits
 * and FFh if so, 0 if not. A number of 80h and more reads behind the two
 * tables. */
uint16_t input_modifiers_ax(uint16_t key)
{
    unsigned at = low(key) >> 3;
    uint16_t held;

    if (input_key_down((int16_t)key) == 0) return 0;
    held = modifiers_held() ^
           locks_reverse(at < 16 ? letter_keys[at] : numlock_keys[at - 16],
                         at < 16 ? numlock_keys[at] : in.down_bits[at - 16],
                         low(key));
    return held == (key & 0xff00) ? held | 0xff : 0;
}

/* [2814:0973] Take the state of the locks and of Shift, Ctrl and Alt from
 * the BIOS and let the bytes of the keyboard come to this file.
 * DEFECT: a left Alt key already held sets the down bit of key 3Bh, which
 * no key has. */
void input_initialize(void)
{
    uint8_t shift = dos_memory[BIOS_SHIFT_STATE];
    uint8_t state = dos_memory[BIOS_KEYBOARD_STATE];
    uint8_t held;

    if (shift & BIOS_CAPS_ON) in.toggle_flags |= TOGGLE_CAPS;
    if (shift & BIOS_NUM_ON) in.toggle_flags |= TOGGLE_NUM;
    if (shift & BIOS_LEFT_SHIFT)
        in.down_bits[BYTE_LEFT_SHIFT] |= DOWN_LEFT_SHIFT;
    held = (uint8_t)((shift & BIOS_RIGHT_SHIFT) << 1);
    held |= dos_memory[BIOS_KEYS_HELD] << 2 & 0x0c;
    if (state & BIOS_RIGHT_ALT) held |= DOWN_RIGHT_ALT;
    in.down_bits[BYTE_CTRL_ALT] = held;
    if (state & BIOS_RIGHT_CTRL)
        in.down_bits[BYTE_RIGHT_CTRL] |= DOWN_RIGHT_CTRL;
    if (state & BIOS_AFTER_E0) in.extended_prefix = 1;
    if (state & BIOS_AFTER_E1) in.pause_prefix = 2;
    in.installed = 1;
}

/* [2814:0A1B] Append a word to the queue; false when it is full. One word
 * always stays free. */
static bool enqueue(uint16_t word)
{
    uint16_t next = (in.write_index + 2) & RING_MASK;

    if (next == in.read_index) return false;
    in.ring[in.write_index >> 1] = word;
    in.write_index = next;
    return true;
}

/* The keypad as the mouse: move the pointer by one step, or with Ctrl to
 * one of nine points, and draw it anew unless its services are busy. x and
 * y are the direction, -1..1. */
static void keypad_move(uint16_t key, int x, int y)
{
    /* [2814:0AB8] The point of a direction, by (y and 3) * 4 + (x and 3);
     * column and row 2 do not occur. */
    static const uint8_t points[16] = {8, 2, 8, 6, 4, 3, 8, 5,
                                       8, 8, 8, 8, 0, 1, 8, 7};

    if (key & KEY_CTRL) {
        unsigned point = points[(y & 3) << 2 | (x & 3)];
        in.record[2] = input_jump_points[2 * point];
        in.record[3] = input_jump_points[2 * point + 1];
    } else {
        const int8_t *step = motion_scale + (key & KEY_SHIFT ? 4 : 1);
        int16_t to_x = (int16_t)(in.record[2] + step[x]);
        int16_t to_y = (int16_t)(in.record[3] + step[y]);
        in.record[2] = to_x < 0 ? 0 : to_x > SCREEN_X_MAX ? SCREEN_X_MAX : to_x;
        in.record[3] = to_y < 0 ? 0 : to_y > SCREEN_Y_MAX ? SCREEN_Y_MAX : to_y;
    }
    mouse_x = in.record[2];
    mouse_y = in.record[3];
    if (mouse_lock == 0) {
        mouse_hide_unlocked();
        mouse_show_unlocked();
    }
}

/* With INPUT_KEYPAD_MOUSE: the key word that a key becomes. Keypad 0 and .
 * (and with INPUT_ENTER_CLICKS Enter, Space and keypad Enter) are the
 * buttons; a direction of the keypad moves the pointer when pressed and
 * leaves KEY_NONE. */
static uint16_t keypad_mouse(uint16_t key)
{
    /* [2814:0A9E] Keypad 7 4 1 . . 8 5 2 . . 9 6 3 from key 5Bh on. */
    uint8_t number = low(key), button = 0;

    if (number == KEY_PAD_0 ||
        (in.cached_flags & INPUT_ENTER_CLICKS &&
         (number == KEY_ENTER || number == KEY_SPACE ||
          number == KEY_PAD_ENTER)))
        button = 1;
    else if (number == KEY_PAD_DOT)
        button = 2;
    if (button) {
        mouse_buttons |= button;
        if (key & KEY_RELEASED) mouse_buttons &= (uint8_t)~button;
        return (key & 0xff00) | (button == 1 ? KEY_MOUSE_LEFT : KEY_MOUSE_RIGHT);
    }
    if (key & KEY_RELEASED || number < KEY_PAD_7 || number > KEY_PAD_3 ||
        (number - KEY_PAD_7) % 5 > 2)
        return key;
    keypad_move(key, (number - KEY_PAD_7) / 5 - 1, (number - KEY_PAD_7) % 5 - 1);
    return KEY_NONE;
}

/* [2814:0A4C] Take note of an event: a key word from the keyboard, one
 * from the mouse, or one the program makes up. In turn:
 *   - with INPUT_KEYPAD_MOUSE keypad keys become buttons and moves of the
 *     pointer; not with Alt;
 *   - the word is queued, a button with the place of the pointer. KEY_NONE
 *     and KEY_UNKNOWN never stay in the queue, a key let go only with
 *     INPUT_RELEASES, a repeat only with INPUT_REPEATS. If the queue has
 *     no room for all words, none is kept and all that follows is skipped;
 *   - the down bit of the key is set or cleared (KEY_NONE sets its own);
 *   - during a recording the event is written to the file, also one that
 *     did not stay in the queue; Scroll Lock is not written.
 * While recording, all events during a file call are dropped. */
void input_event_helper(int16_t event)
{
    uint16_t key = (uint16_t)event;
    uint16_t start;
    int32_t size = 4;
    uint8_t number;
    bool pressed;

    in.cached_flags = input_flags;
    in.record[2] = mouse_x;
    in.record[3] = mouse_y;
    if (recording_mode == RECORDING_RECORD && file_activity != 0) return;
    if (key == 0) return;
    if (in.cached_flags & INPUT_KEYPAD_MOUSE && !(key & KEY_ALT))
        key = keypad_mouse(key);
    number = low(key);

    start = in.write_index;
    if (!enqueue(key)) goto full;
    if (number == KEY_NONE || number == KEY_MOUSE_LEFT ||
        number == KEY_MOUSE_RIGHT) {
        if (!enqueue((uint16_t)in.record[2])) goto full;
        if (!enqueue((uint16_t)in.record[3])) goto full;
        size = 8;
    }

    pressed = true;
    if (number == KEY_NONE || number == KEY_UNKNOWN) {
        in.write_index = start;
    } else if (key & KEY_RELEASED) {
        pressed = false;
        if (!(in.cached_flags & INPUT_RELEASES) && number != KEY_MOUSE_LEFT &&
            number != KEY_MOUSE_RIGHT)
            in.write_index = start;
    }
    number &= 0x7f;
    if (pressed && in.down_bits[number >> 3] & 1 << (number & 7) &&
        !(in.cached_flags & INPUT_REPEATS))
        in.write_index = start;
    down_bit_set(number, pressed);

    if (recording_mode == RECORDING_RECORD && low(key) != KEY_SCROLL_LOCK) {
        in.record[0] = (int16_t)key;
        in.record[1] = (int16_t)recording_ticks;
        file_write(recording_file, in.record, size);
        recording_ticks = 0;
    }
    return;
full:
    in.write_index = start;
}

/* The old end of the handler for bytes the BIOS gets as well. The other end
 * (irq_swallow) told the keyboard that its byte was taken and cleared the
 * mark of E0h in the BIOS byte 40:96h, which the machine layer does. */
static void to_bios(void) { ++in.chain_count; }

/* [2814:0D49] The handler of interrupt 9. Makes the key word and hands it
 * to input_event_helper. The BIOS gets the keys of is_filtered, those of
 * special_keys whose option bit is on, Ctrl+Alt+Delete, and with
 * INPUT_KEYS_TO_BIOS the others too. Pause goes by its own option bit in
 * any case, and a code behind E0h that is not in the table is dropped.
 * DEFECT: with Num Lock on, Ctrl+Alt+Delete does not get to the BIOS.
 * ORIGINAL: Alt+S and Alt+M computed the reverse of the sound and music
 * switch and dropped it; that is left out. */
static void irq9(uint8_t code)
{
    uint8_t shift = dos_memory[BIOS_SHIFT_STATE];
    uint16_t key = 0, held;
    uint8_t number = code;
    bool passed;

    in.toggle_flags &= ~(TOGGLE_CAPS | TOGGLE_NUM);
    if (shift & BIOS_CAPS_ON) in.toggle_flags |= TOGGLE_CAPS;
    if (shift & BIOS_NUM_ON) in.toggle_flags |= TOGGLE_NUM;
    in.enhanced_keyboard =
        (dos_memory[BIOS_KEYBOARD_STATE] & BIOS_ENHANCED) != 0;
    in.cached_flags = input_flags;

    /* The history of scan codes lies behind the 16 bytes of down bits. */
    in.down_bits[16 + in.scan_history_index] = code;
    in.scan_history_index = (in.scan_history_index + 1) & 15;

    /* Pause sends E1 1D 45, and E1 9D C5: all six bytes go one way. */
    if (code == 0xe1) in.pause_prefix = 3;
    if (in.pause_prefix) {
        --in.pause_prefix;
        if (input_flags & INPUT_PASS_PAUSE) to_bios();
        return;
    }
    if (code == 0xe0) {
        in.extended_prefix = 1;
        to_bios();
        return;
    }
    if (code & 0x80) {
        number &= 0x7f;
        key = KEY_RELEASED;
    }

    if (in.extended_prefix) {
        int i = 0;
        in.extended_prefix = 0;
        in.scan_failed = 1;
        while (i < ENHANCED_KEYS && extended_scans[i] != number) ++i;
        if (i >= ENHANCED_KEYS - 1) return;
        number = enhanced_numbers[i];
        in.scan_failed = 0;
    } else {
        /* FAh, with which the keyboard answers, is a number of its own. */
        number = number == 0x7a ? KEY_ACKNOWLEDGE : key_of_scan(number);
    }

    /* Ctrl with Num Lock is the Pause key of the older keyboard. */
    held = modifiers_held();
    if (number == KEY_NUM_LOCK && !in.enhanced_keyboard &&
        !(input_flags & INPUT_PASS_PAUSE) &&
        !(in.down_bits[BYTE_RIGHT_CTRL] & DOWN_RIGHT_CTRL) &&
        in.down_bits[BYTE_CTRL_ALT] & DOWN_LEFT_CTRL)
        return;
    key = remap(key | held | number);
    key ^= locks_reverse(letter_keys[low(key) >> 3 & 15],
                         numlock_keys[low(key) >> 3 & 15], low(key));
    in.last_modifiers = key >> 8;

    /* Ctrl+Alt+Delete belongs to the BIOS; it is no event. */
    if (key == (KEY_CTRL | KEY_ALT | KEY_PAD_DOT) ||
        key == (KEY_CTRL | KEY_ALT | KEY_DELETE)) {
        to_bios();
        return;
    }

    input_event_helper((int16_t)key);
    if (low(key) == KEY_ESCAPE && in.escape_callback) in.escape_callback();

    passed = is_filtered(low(key)) || input_flags & INPUT_KEYS_TO_BIOS;
    for (int i = 0; i < SPECIAL_KEYS - 1; ++i)
        if (special_keys[i] == key && special_masks[i] & input_flags)
            passed = true;
    if (passed) to_bios();
}

/* A byte has come from the keyboard. Which bytes the BIOS got is counted
 * (chain_count) but needs no answer: those it did not get change nothing in
 * what the program sees of it. */
void dos_keyboard_scancode(uint8_t code)
{
    if (in.installed) irq9(code);
}

/* [2814:0F7C] The bytes of the keyboard go to the BIOS alone again. */
void input_shutdown(void) { in.installed = 0; }
