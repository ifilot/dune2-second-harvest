/* The key number that goes with a character: the shortcut key of a button
 * from the first letter of its text.
 *
 * Replaces src/dune2/engine/input/keyxlat.asm (segment 2806, directory row
 * 84): ui_shortcut_keys [2806:0004] and ui_shortcut_translate [2806:00D2].
 *
 * Key numbers are explained at the head of keyboard.asm. Character 00h..CDh
 * gives the key, 0 is no key. Both letters of a key give the same number.
 * DEFECT: '?' gives 65, the left mouse button, and not 55, its key.
 *
 * QUIRK: the original does not check the character against the end of its
 * table. Characters CEh..FFh read the bytes that follow the table in the
 * original image: the code of ui_shortcut_translate and what comes after
 * it. Those 50 bytes are reproduced here as the values the original reads
 * (from build of the reference DUNE2.EXE, v1.0). They are not a key table;
 * they change if the routine's code changes.
 */
#include <stdint.h>

uint8_t ui_shortcut_keys[256] = {
    /* 00: control codes: 08h Backspace, 09h Tab, 0Dh Enter */
    0, 0, 0, 0, 0, 0, 0, 0, 15, 16, 0, 0, 0, 43, 0, 0,
    /* 10: 1Bh Escape */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 110, 0, 0, 0, 0,
    /* 20: space ! " # $ % & ' ( ) * + , - . / */
    61, 2, 41, 4, 5, 6, 8, 41, 10, 11, 100, 106, 53, 12, 54, 95,
    /* 30: 0 1 2 3 4 5 6 7 8 9 : ; < = > ? */
    11, 2, 3, 4, 5, 6, 7, 8, 9, 10, 40, 40, 53, 13, 54, 65,
    /* 40: @ A..O */
    3, 31, 50, 48, 33, 19, 34, 35, 36, 24, 37, 38, 39, 52, 51, 25,
    /* 50: P..Z [ \ ] ^ _ */
    26, 17, 20, 32, 21, 23, 49, 18, 47, 22, 46, 27, 29, 28, 7, 12,
    /* 60: ` a..o */
    1, 31, 50, 48, 33, 19, 34, 35, 36, 24, 37, 38, 39, 52, 51, 25,
    /* 70: p..z { | } ~, no key */
    26, 17, 20, 32, 21, 23, 49, 18, 47, 22, 46, 27, 29, 28, 1, 0,
    /* 80: 8Fh is Alt+F10 */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 121,
    /* 90: Alt+F9..F1, Ctrl+F10..F4 */
    120, 119, 118, 117, 116, 115, 114, 113, 112, 121, 120, 119, 118, 117, 116, 115,
    /* A0: Ctrl+F3..F1, Shift+F10..F1, Delete, Insert, Page Down */
    114, 113, 112, 121, 120, 119, 118, 117, 116, 115, 114, 113, 112, 76, 75, 86,
    /* B0: Down, End, -, Right, keypad 5, Left, -, Page Up, Up, Home, -,
     *     -, F10..F7 */
    84, 81, 0, 89, 97, 79, 0, 85, 83, 80, 0, 0, 121, 120, 119, 118,
    /* C0: F6..F1, then the keys 41h..48h, of which 41h and 42h are the
     *     mouse buttons */
    117, 116, 115, 114, 113, 112, 65, 66, 67, 68, 69, 70, 71, 72,
    /* CE..FF: read past the table in the original, see the QUIRK above */
    0x55, 0x8b, 0xec, 0x53, 0x8b, 0x5e, 0x06, 0x8a, 0xe7, 0x32,
    0xff, 0x2e, 0x8a, 0x87, 0x04, 0x00, 0x5b, 0x5d, 0xcb, 0x00,
    0xff, 0x00, 0x01, 0xf0, 0x00, 0x10, 0xa0, 0x00, 0x00, 0x00,
    0x3f, 0x01, 0x00, 0x00, 0x3f, 0x01, 0x45, 0x00, 0x3f, 0x01,
    0x89, 0x00, 0xa0, 0x00, 0x89, 0x00, 0x00, 0x00, 0x89, 0x00
};

/* The key number for a character; the high byte of the argument comes back
 * as it was. The original reads the table at the low byte only. */
int16_t ui_shortcut_translate(int16_t character)
{
    uint16_t c = (uint16_t)character;
#ifdef MUTATE
    /* MUTATE: the table is read one entry off. */
    uint16_t ax = (uint16_t)((c & 0xff00u) | ui_shortcut_keys[(c & 0xffu) ^ 1u]);
#else
    uint16_t ax = (uint16_t)((c & 0xff00u) | ui_shortcut_keys[c & 0xffu]);
#endif
    return (int16_t)ax;
}
