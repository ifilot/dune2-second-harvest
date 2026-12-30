/* A new shape for the mouse pointer, and the variables of the pointer.
 *
 * Replaces src/dune2/engine/input/mousespr.asm (segment 2978, row 90, and
 * the data DS:676A..67B1). The DEFECT and ORIGINAL marks are those of that
 * file. */
#include <stdbool.h>
#include <stddef.h>

#include "mouse.h"
#include "../files/decode.h"

int16_t mouse_backing_capacity = 0;     /* [DS:676A] bytes the background
                                         * buffer holds */
int16_t mouse_sprite_capacity = 0;      /* [DS:676C] bytes the shape buffer
                                         * holds */
uint16_t mouse_lock = 0;                /* [DS:676E] lock of the pointer
                                         * services: 0 when free */
int16_t mouse_x = 0, mouse_y = 0;       /* [DS:6770] position */
int16_t mouse_click_x = 0;              /* [DS:6774] position of the button */
int16_t mouse_click_y = 0;              /* event last read (keyboard.c) */
uint16_t mouse_x_doubled = 0;           /* [DS:6778] the driver's x is twice
                                         * the screen x; not on the host */
int16_t mouse_hide_depth = 0;           /* [DS:677A] 0: the pointer is shown;
                                         * else how often it was hidden */
int16_t mouse_left = 0, mouse_right = 0; /* [DS:677C] movement limits */
int16_t mouse_top = 0, mouse_bottom = 0;
int16_t mouse_height = 0;               /* [DS:6784] rows of the shape */
int16_t mouse_width_columns = 0;        /* its width / 8 + 2 */
int16_t mouse_hot_x = 0, mouse_hot_y = 0; /* [DS:6788] the point of the shape
                                         * that is at the pointer position */
int16_t mouse_last_x = 0;               /* [DS:678C] position last handled by */
int16_t mouse_last_y = 0;               /* the mouse handler */
uint16_t mouse_hide_area_state = 0;     /* [DS:6790] area of
                                         * mouse_hide_in_area: count, flags */
uint16_t mouse_hide_area_left = 0, mouse_hide_area_top = 0;
uint16_t mouse_hide_area_right = 0, mouse_hide_area_bottom = 0;
uint8_t *mouse_backing = NULL;          /* [DS:679A] the screen under the
                                         * pointer */
uint8_t *mouse_sprite = NULL;           /* [DS:679E] private, uncompressed
                                         * copy of the shape */
void *mouse_record = NULL;              /* [DS:67A2] mousedrv.c */
uint8_t mouse_present = 0;              /* [DS:67A6] 1: there is a mouse */
uint8_t mouse_disabled = 0;             /* [DS:67A7] nonzero: services off */
uint8_t mouse_events_enabled = 1;       /* [DS:67A8] 0: the handler does
                                         * nothing; no writer is known */
uint8_t mouse_buttons = 0;              /* [DS:67A9] held: bit 0 left, 1 right */
int16_t mouse_saved_rect[4] = {0};      /* [DS:67AA] the rectangle in the
                                         * background buffer: column, y, width
                                         * in columns, rows; width 0: none */

/* A shape: a word of flags at 0, and these. All words may be unaligned. */
enum {
    SHAPE_WIDTH = 3,                    /* word: pixels */
    SHAPE_HEIGHT = 5,                   /* byte: rows */
    SHAPE_STORED = 6,                   /* word: bytes of the whole shape */
    SHAPE_DECODED = 8,                  /* word: bytes of the pixel data */
    SHAPE_HEADER_BYTES = 10,
    SHAPE_COLOUR_BYTES = 16,
    SHAPE_HAS_COLOURS = 1,              /* a table of 16 colours follows */
    SHAPE_UNCOMPRESSED = 2              /* the pixel data are not packed */
};

static uint16_t word_at(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static void copy_up(uint8_t *to, const uint8_t *from, unsigned count)
{
    while (count--) *to++ = *from++;
}

/* Make a buffer hold at least this many bytes; false when there is no
 * memory. ORIGINAL: the capacity is compared as a signed number. */
static bool grow(uint8_t **buffer, int16_t *capacity, uint16_t bytes)
{
    uint32_t largest;

    if (*capacity >= (int16_t)bytes) return true;
    if (*buffer) {
        memory_release(*buffer);
        *buffer = NULL;
        *capacity = 0;
    }
    largest = (uint32_t)memory_largest_free();
    if (largest < bytes) return false;
    /* The result is stored only when there is one. */
    uint8_t *block = memory_allocate(bytes, 0);
    if (!block) return false;
    *buffer = block;
    *capacity = (int16_t)bytes;
    return true;
}

/* [2978:0004] Make shape the pointer: grow the two buffers when they are
 * too small, copy the shape (unpacking it) and replace the old pointer by
 * the new one (not drawn while the pointer is hidden). Returns the private
 * copy. Without a shape, or with the services off, nothing changes.
 * DEFECT: when an allocation fails the pointer stays hidden and the
 * buffers already released stay released. */
void *mouse_sprite_update(int16_t hot_x, int16_t hot_y, void *shape)
{
    const uint8_t *from = shape;
    uint16_t bytes, flags;

    if (!shape || mouse_disabled) return mouse_sprite;
    while (mouse_lock != 0) host_service();
    ++mouse_lock;
    page_window_restore(mouse_record);
    mouse_hide_unlocked();
    page_window_save();

    bytes = rectangle_size((int16_t)((word_at(from + SHAPE_WIDTH) >> 3) + 2),
                           from[SHAPE_HEIGHT]);
    if (!grow(&mouse_backing, &mouse_backing_capacity, bytes)) goto unlock;
    flags = word_at(from);
    bytes = (uint16_t)(word_at(from + SHAPE_DECODED) + SHAPE_HEADER_BYTES);
    if (flags & SHAPE_HAS_COLOURS) bytes += SHAPE_COLOUR_BYTES;
    if (!grow(&mouse_sprite, &mouse_sprite_capacity, bytes)) goto unlock;

    if (flags & SHAPE_UNCOMPRESSED) {
        copy_up(mouse_sprite, from, word_at(from + SHAPE_STORED));
    } else {
        /* The header, marked as not packed, and the colour table; then the
         * pixels, unpacked by way of the scratch buffer. */
        unsigned head = SHAPE_HEADER_BYTES;
        uint16_t size = word_at(from + SHAPE_DECODED);
        if (flags & SHAPE_HAS_COLOURS) head += SHAPE_COLOUR_BYTES;
        copy_up(mouse_sprite, from, head);
        mouse_sprite[0] |= SHAPE_UNCOMPRESSED;
        resource_decode4((uint8_t *)shape + head, sprite_scratch, size);
        copy_up(mouse_sprite + head, sprite_scratch, size);
    }

    mouse_hot_x = hot_x;
    mouse_hot_y = hot_y;
    mouse_height = mouse_sprite[SHAPE_HEIGHT];
    mouse_width_columns =
        (int16_t)((word_at(mouse_sprite + SHAPE_WIDTH) >> 3) + 2);
    page_window_restore(mouse_record);
    mouse_show_unlocked();
    page_window_save();
unlock:
    --mouse_lock;
    return mouse_sprite;
}
