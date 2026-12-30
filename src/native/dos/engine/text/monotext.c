/* Text console on a monochrome display adapter, 80 by 25, buffer at
 * B000:0000 (here dos_memory + B0000h), cursor through ports 3B4h/3B5h
 * (here dos_outportb). Replaces src/dune2/engine/text/monotext.asm
 * [294A:000A..0240]. The direction flag is taken to be clear, as C leaves
 * it. */
#include "monotext.h"

#include "../../dos.h"

#ifndef MONO_TEXT_ROWS
#define MONO_TEXT_ROWS 25
#endif
#define TEXT_COLUMNS 80
#define ROW_BYTES 160
#define PAGE_WORDS 2000
#define SCROLL_WORDS 1920
#define CRTC_INDEX 0x3b4
#define CURSOR_HIGH 0x0e
#define CURSOR_LOW 0x0f

#define VIDEO (dos_memory + 0xb0000)

static uint16_t mono_column, mono_row, mono_offset;

static const uint8_t box_characters[4][8] = {
    {0xda, 0xc4, 0xbf, 0xb3, 0xd9, 0xc4, 0xc0, 0xb3},
    {0xd5, 0xcd, 0xb8, 0xb3, 0xbe, 0xcd, 0xd4, 0xb3},
    {0xd6, 0xc4, 0xb7, 0xba, 0xbd, 0xc4, 0xd3, 0xba},
    {0xc9, 0xcd, 0xbb, 0xba, 0xbc, 0xcd, 0xc8, 0xba},
};

/* Clockwise from the top left: column step, row step, kind (0 corner,
 * 1 horizontal edge, 2 vertical edge). */
static const int8_t box_path[8][3] = {
    {1, 0, 0}, {1, 0, 1}, {0, 1, 0}, {0, 1, 2},
    {-1, 0, 0}, {-1, 0, 1}, {0, -1, 0}, {0, -1, 2},
};

static void store_word(uint16_t at, uint16_t value)
{
    VIDEO[at] = (uint8_t)value;
    VIDEO[(uint16_t)(at + 1)] = (uint8_t)(value >> 8);
}

/* [294A:0010] The row counts by its low byte, signed. */
static void mono_cursor(uint16_t column, uint16_t row)
{
    uint16_t cell = (uint16_t)((int8_t)row * TEXT_COLUMNS + column);

    dos_outportb(CRTC_INDEX, CURSOR_HIGH);
    dos_outportb(CRTC_INDEX + 1, (uint8_t)(cell >> 8));
    dos_outportb(CRTC_INDEX, CURSOR_LOW);
    dos_outportb(CRTC_INDEX + 1, (uint8_t)cell);
    mono_offset = (uint16_t)(cell * 2);
    mono_column = column;
    mono_row = row;
}

/* [294A:006F] The cursor of the adapter is not moved. */
static void mono_scroll(uint16_t lines)
{
    while (lines--) {
        uint16_t to = 0, from = ROW_BYTES;

        for (int i = 0; i < SCROLL_WORDS; i++, to += 2, from += 2)
            store_word(to, (uint16_t)(VIDEO[from] | VIDEO[from + 1] << 8));
        mono_row--;
        mono_offset = (uint16_t)(mono_offset - ROW_BYTES);
        for (int i = 0; i < TEXT_COLUMNS; i++, to += 2) store_word(to, 0);
    }
}

/* [294A:00B2] One cell at the cursor, one column on. */
static void mono_character(uint8_t character, uint8_t attribute)
{
    store_word(mono_offset, (uint16_t)(character | attribute << 8));
    mono_column++;
    mono_cursor(mono_column, mono_row);
}

/* [294A:004E] Zero words and the cursor home. */
void console_clear(void)
{
    for (int i = 0; i < PAGE_WORDS; i++) store_word((uint16_t)(2 * i), 0);
    mono_cursor(0, 0);
}

/* [294A:00E4] Nothing if width or height is below 2, unsigned. */
void console_box(int16_t column, int16_t row, int16_t width, int16_t height,
                 int16_t attribute, int16_t style)
{
    uint16_t across = (uint16_t)width, down = (uint16_t)height;
    uint16_t old_column, old_row;

    if (across < 2 || down < 2) return;
    across -= 2;
    down -= 2;
    old_column = mono_column;
    old_row = mono_row;
    mono_cursor((uint16_t)column, (uint16_t)row);
    for (int i = 0; i < 8; i++) {
        const int8_t *step = box_path[i];
        uint16_t count = step[2] == 1 ? across : step[2] == 2 ? down : 1;

        while (count--) {
            uint16_t next_column, next_row;

            mono_character(box_characters[style & 3][i], (uint8_t)attribute);
            next_row = (uint16_t)(mono_row + step[1]);
            next_column = (uint16_t)(mono_column + step[0] - 1);
            mono_cursor(next_column, next_row);
        }
    }
    mono_cursor(old_column, old_row);
}

/* [294A:018B] A carriage return goes to the next row at the starting column,
 * the right edge to column 0 of the next; below the last row the screen
 * scrolls by one. */
void console_print_at(const char *text, int16_t column, int16_t row,
                      int16_t attribute)
{
    const uint8_t *at = (const uint8_t *)text;
    uint16_t line = (uint16_t)row;

    if (!at) return;
    mono_cursor((uint16_t)column, line);
    while (*at) {
        uint8_t character = *at++;

        if (character == 13) {
            mono_cursor((uint16_t)column, ++line);
        } else {
            mono_character(character, (uint8_t)attribute);
            if (mono_column >= TEXT_COLUMNS) mono_cursor(0, ++line);
        }
        if (mono_row >= MONO_TEXT_ROWS) {
            mono_scroll(1);
            line--;
        }
    }
}

/* [294A:021B] At the cursor, attribute 2. */
void console_print(char *text)
{
    console_print_at(text, (int16_t)mono_column, (int16_t)mono_row, 2);
}
