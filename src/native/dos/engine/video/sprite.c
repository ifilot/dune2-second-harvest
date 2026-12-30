/* Sprites: raster_draw, which draws one sprite on a page, clipped to a
 * screen window, and the routines around it. Replaces
 * src/dune2/engine/video/sprite.asm, resident segment 2738, data
 * DS:6628..6631. Addresses [seg:off] are those of the original.
 *
 * The registers of the original are kept as 16-bit variables, so that
 * counts wrap and clip as they did: DI is an offset into the page (it
 * wraps at 64 KiB: a page buffer must be 65536 bytes), CX the count of a
 * row routine, DX the fraction of a scaled row.
 *
 * Pages and far pointers:
 *   the page           resource_slot_even(page), a pointer into dos_memory
 *   raster_lookup_a/b  segments, as in DOS: offset 0 is dos_memory + 16 * it
 *   sprite_scratch     a far pointer, a host pointer
 * A null sprite is NULL (in DOS, segment plus offset 0).
 *
 * -DDUNE2_V107 gives the module of v1.07 (src/dune2-v107). Westwood changed:
 * sprite_select reads two words per sprite (offset from the word behind the
 * count, and a number added to the segment); wobbling pixels are copied from
 * 1..5 pixels to the right, not 2..6; of the priority page only bits 0..2
 * count; a row routine given a count of 0 reads nothing; and scaled rows cut
 * off at the side they start at come out in the right place. */
#include <stdarg.h>
#include <stddef.h>

#include "../../dos.h"
#include "../../cost.h"
#include "../files/decode.h"
#include "graphics.h"                   /* page_row_offsets */

/* The public data, DS:6628..6631. */
uint8_t *sprite_scratch;                /* work area for packed sprites */
uint16_t sprite_scratch_capacity;       /* its size; no reader */
uint16_t raster_lookup_a;               /* segment of the priority page */
uint16_t raster_lookup_b;               /* segment of the cover page */

/* The variables of the code segment that live from one draw to the
 * next. wobble_index is not static so that a test can read it. */
uint16_t sprite_wobble_index;           /* [2738:004C] */
#ifdef DUNE2_V107
uint16_t sprite_wobble_distance = 1;    /* [2738:005E] */
#else
uint16_t sprite_wobble_distance = 5;    /* [2738:005E] */
#endif
uint16_t sprite_dither_step;            /* [2738:0060] */
uint16_t sprite_dither_fraction;        /* [2738:0062] */

/* Two bytes that reach the dither fraction through the defect of the
 * priority wobble routines and that are parts of DOS addresses: the high
 * byte of the segment of the source rows and of the offset of the
 * palette. Only their being zero or not shows. No call in the program
 * asks for DRAW_PRIORITY. */
uint8_t sprite_model_source_bh = 0x10;
uint8_t sprite_model_palette_bh = 0;

#define SCREEN_WIDTH        320
#define DRAW_MIRROR         0x0001
#define DRAW_UPSIDE_DOWN    0x0002
#define DRAW_SCALED         0x0004
#define DRAW_REMAP          0x0100
#define DRAW_WOBBLE         0x0200
#define DRAW_OWN_PALETTE    0x0400
#define DRAW_PRIORITY       0x0800
#define DRAW_DITHER         0x1000
#define DRAW_PALETTE        0x2000
#define DRAW_IN_WINDOW      0x4000
#define DRAW_CENTRED        0x8000
#define SPRITE_HAS_PALETTE  0x0001
#define SPRITE_NOT_PACKED   0x0002
#define FULL_SCALE          0x0100
#define ROW_REST            0xffff

#ifndef SPRITE_MUTATE_WOBBLE
#define SPRITE_MUTATE_WOBBLE 2          /* -D for the rejection check */
#endif

#ifdef DUNE2_V107
static const uint16_t wobble_offsets[8] = {1, 3, 2, 5, 4, 3, 2, 1};
#define PRIORITY_MASK       0x07        /* and 7Fh, and 87h */
#else
static const uint16_t wobble_offsets[8] = {2, 4, 6, 4, 2, 4, 6, 4};
#define PRIORITY_MASK       0x7f
#endif

static uint16_t word_at(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

/* [2738:0068] Sprite number index of a table of sprites, or NULL.
 * The original of v1.07 returns the pointer normalized; a host pointer has no
 * second form. */
uint8_t *sprite_select(uint8_t *table, int16_t index)
{
    uint16_t offset;

    if (table == NULL || (uint16_t)index >= word_at(table))
        return NULL;
#ifdef DUNE2_V107
    {
        const uint8_t *entry = table + (uint16_t)(2 + 4 * (uint16_t)index);

        offset = word_at(entry);
        return offset ? table + 2 + offset + 16u * word_at(entry + 2) : NULL;
    }
#else
    offset = word_at(table + (uint16_t)(2 + 2 * (uint16_t)index));
    return offset ? table + offset : NULL;
#endif
}

/* [2738:00A2] The flags word of a sprite, 0 for NULL. */
int16_t sprite_flags_get(void *sprite)
{
    return sprite ? (int16_t)word_at(sprite) : 0;
}

/* [2738:00B7] The word at +6, the size in bytes; 0 for NULL. */
uint16_t sprite_size(void *sprite)
{
    return sprite ? word_at((const uint8_t *)sprite + 6) : 0;
}

/* [2738:00CE] width * scale / 256, the low 16 bits. NULL is not tested
 * in the original; here it must not be passed. */
uint16_t sprite_scaled_width(void *sprite, uint16_t scale)
{
    return (uint16_t)((uint32_t)word_at((const uint8_t *)sprite + 3) * scale >> 8);
}

/* [2738:00E6] The same for the height, a byte at +2. */
uint16_t sprite_scaled_height(void *sprite, uint16_t scale)
{
    return (uint16_t)((uint32_t)((const uint8_t *)sprite)[2] * scale >> 8);
}

/* [2738:0101] Choose the pages of DRAW_PRIORITY: the odd slots. */
void raster_lookup_slots(int16_t priority_page, int16_t cover_page)
{
    raster_lookup_a = dos_fp_seg(resource_slot((uint16_t)priority_page));
    raster_lookup_b = dos_fp_seg(resource_slot((uint16_t)cover_page));
}

/* [2738:087C] */
void sprite_scratch_set(uint8_t *buffer, uint16_t capacity)
{
    sprite_scratch_capacity = capacity;
    sprite_scratch = buffer;
}

#ifndef COST_OF_A_ROW
#define COST_OF_A_ROW 28 /* cycles; -D for the rejection check */
#endif

/* The stack frame of raster_draw and the registers the row and pixel
 * routines work with. */
struct draw {
    const uint8_t *src;             /* DS:SI */
    uint8_t *page;                  /* ES */
    uint16_t di, dx, bx;
    uint8_t al;                     /* colour held by draw_scaled */
    uint16_t row_left, x_fraction, scale_x;
#ifdef DUNE2_V107
    uint16_t skip_left, skip_screen;    /* of a scaled row: source, screen */
#endif
    const uint8_t *remap, *palette;
    uint16_t remap_count;
    uint8_t priority;
    unsigned pixel;                 /* bits 8..11 of the flags */
    unsigned pixel_cycles;          /* of one pixel, with the loop around it */
    int mirrored, scaled;
};

static uint8_t remap_colour(const struct draw *d, uint8_t c)
{
    uint16_t n = d->remap_count;

    do
        c = d->remap[c];
    while (--n);
    return c;
}

/* The byte at offset of the segment in a segment global. */
static uint8_t segment_byte(uint16_t segment, uint16_t offset)
{
    return dos_memory[16u * segment + offset];
}

/* The instructions for one pixel, by bits 8..10 of the flags: those of the
 * loop in the paint routine, those of the pixel routine, and two for each time
 * that a colour goes through the table. DRAW_WOBBLE without a step moves every
 * pixel. A priority adds its test. */
static unsigned pixel_cycles(const struct draw *d)
{
    static const uint8_t routine[8] = {2, 8, 11, 9, 6, 10, 11, 9};
    unsigned cycles = (d->scaled ? 8u : 6u) + routine[d->pixel & 7];

    if (d->pixel & 1) cycles += 2u * d->remap_count;
    if (d->pixel & 8) cycles += 7;
    return cycles;
}

static void shift_pixel(struct draw *d)
{
    d->page[d->di] = d->page[(uint16_t)(d->di + sprite_wobble_distance)];
}

/* [2738:0546..072B] Write one pixel; c is a colour of the sprite, not 0
 * (0 only from the defect of scaled clipping). */
static void pixel(struct draw *d, uint8_t c)
{
    uint8_t *at = d->page + d->di;
    uint16_t sum;

    dos_cycles += d->pixel_cycles;

    if (d->pixel & 8) {                         /* DRAW_PRIORITY */
        uint8_t level = segment_byte(raster_lookup_a, d->di);
        int front;

        level &= PRIORITY_MASK;
        d->bx = (uint16_t)((d->bx & 0xff00) | level);
        front = (int8_t)d->priority >= (int8_t)level;
        if (!front)
            c = segment_byte(raster_lookup_b, d->di);
        switch (d->pixel & 7) {
        case 0:
            break;
        case 1:
            if (front)
                c = remap_colour(d, c);
            break;
        case 2:                                 /* wobble */
            if (front) {
                d->bx = (uint16_t)(sprite_dither_fraction + sprite_dither_step);
                if (d->bx >> 8) {
                    d->bx &= 0xff;
                    c = d->page[(uint16_t)(d->di + sprite_wobble_distance)];
                }
            }
            sprite_dither_fraction = d->bx;     /* DEFECT when covered */
            break;
        case 3:
        case 7:
            if (front)
                c = remap_colour(d, *at);
            break;
        case 4:
            if (front)
                c = d->palette[c];
            break;
        case 5:
            if (front)
                c = remap_colour(d, d->palette[c]);
            break;
        case 6:
            if (!front) {
                sprite_dither_fraction = d->bx; /* DEFECT */
                break;
            }
            d->bx = (uint16_t)(sprite_dither_fraction + sprite_dither_step);
            if (d->bx >> 8) {
                d->bx &= 0xff;
                c = d->page[(uint16_t)(d->di + sprite_wobble_distance)];
                sprite_dither_fraction = d->bx;
            } else {
                sprite_dither_fraction = d->bx;
                d->bx = (uint16_t)(sprite_model_palette_bh << 8);
                c = d->palette[c];
            }
            break;
        }
        *at = c;
        return;
    }
    switch (d->pixel & 7) {
    case 0:
        *at = c;
        break;
    case 1:
        *at = remap_colour(d, c);
        break;
    case 2:                                     /* wobble */
    case 6:                                     /* palette, wobble */
        sum = (uint16_t)(sprite_dither_fraction + sprite_dither_step);
        if (!(sum >> 8)) {
            sprite_dither_fraction = sum;
            *at = (d->pixel & 4) ? d->palette[c] : c;
        } else {
            sprite_dither_fraction = sum & 0xff;
            shift_pixel(d);
        }
        break;
    case 3:                                     /* remap what is there */
    case 7:
        *at = remap_colour(d, *at);
        break;
    case 4:
        *at = d->palette[c];
        break;
    case 5:
        *at = remap_colour(d, d->palette[c]);
        break;
    }
}

/* xor ax,ax ; repne scasb. Returns the zero flag: a 0 was found, or the
 * count was 0 at the start. */
static int scan_zero(struct draw *d, uint16_t *cx)
{
    dos_cycles += 7;
    if (*cx == 0)
        return 1;
    do {
        dos_cycles++;
        --*cx;
        if (*d->src++ == 0)
            return 1;
    } while (*cx);
    return 0;
}

/* Read over *cx source pixels. Returns with *cx 0 or minus the pixels a
 * clear run goes on behind them; 0 returned means the count ran out. */
static int scan_pixels(struct draw *d, uint16_t *cx)
{
#ifdef DUNE2_V107
    if (*cx == 0)
        return 0;
#endif
    while (scan_zero(d, cx)) {
        uint8_t run = *d->src++;
        int left = (int16_t)(uint16_t)(*cx + 1) - run;

        *cx = (uint16_t)(*cx + 1 - run);
#ifdef DUNE2_V107
        if (left == 0)
            return 0;               /* a run that ends here is like none */
        if (left < 0)
            return 1;
#else
        if (left <= 0)
            return 1;
#endif
    }
    return 0;
}

/* [2738:04D8] [050D] [0758] [07EA] The skip routines. */
static uint16_t skip(struct draw *d, uint16_t cx)
{
    uint32_t product;
    uint16_t on_screen;

    dos_cycles += d->scaled ? 35 : 13;
    if (!d->scaled) {
        scan_pixels(d, &cx);
        if (d->mirrored) {
            d->di = (uint16_t)(d->di + cx);
        } else {
            d->bx = (uint16_t)(sprite_model_source_bh << 8);
            d->di = (uint16_t)(d->di - cx);
        }
        return cx;
    }
#ifndef DUNE2_V107
    if (cx == ROW_REST) {
        cx = d->row_left;
        if (cx == 0)
            return 0;
    }
#endif
    d->row_left = (uint16_t)(d->row_left - cx);
    d->bx = (uint16_t)(sprite_model_source_bh << 8);
    if (!scan_pixels(d, &cx)) {
        d->dx = d->x_fraction;
        return cx;
    }
    d->row_left = (uint16_t)(d->row_left + cx);
#ifdef DUNE2_V107
    /* from the start of the row; the pixels in front of the window are
     * taken off */
    product = (uint32_t)(uint16_t)(0 - cx + d->skip_left) * d->scale_x;
    on_screen = (uint16_t)((product >> 8) - d->skip_screen);
#else
    product = (uint32_t)(uint16_t)(0 - cx) * d->scale_x + d->x_fraction;
    on_screen = (uint16_t)(product >> 8);
#endif
    d->dx = (uint16_t)(product & 0xff);
    d->di = (uint16_t)(d->mirrored ? d->di - on_screen : d->di + on_screen);
    return (uint16_t)(0 - on_screen);
}

/* Pass over the rest of a source row; count is what raster_draw holds in CX,
 * which a scaled row does not use. In v1.0 the skip routine does this. */
static void skip_rest(struct draw *d, uint16_t count)
{
#ifdef DUNE2_V107
    if (d->scaled) {
        /* [rest_scaled] DI stays. */
        count = d->row_left;
        if (count) {
            d->bx = (uint16_t)(sprite_model_source_bh << 8);
            scan_pixels(d, &count);
        }
        return;
    }
#endif
    skip(d, count);
}

/* [2738:04F8] [052F] [07A4] [0836] The paint routines. */
static uint16_t paint(struct draw *d, uint16_t cx)
{
    uint16_t step = d->mirrored ? 0xffff : 1;
    uint8_t colour, run;
    uint32_t product;
    uint16_t on_screen;

    if (!d->scaled) {
        for (;;) {
            colour = *d->src++;
            if (colour) {
                pixel(d, colour);
                d->di = (uint16_t)(d->di + step);
                if (--cx == 0)
                    return cx;
            } else {
                int left;

                run = *d->src++;
                dos_cycles += 7;
                d->di = (uint16_t)(d->mirrored ? d->di - run : d->di + run);
                left = (int16_t)cx - run;
                cx = (uint16_t)(cx - run);
                if (left <= 0)
                    return cx;
            }
        }
    }
    for (;;) {
#ifdef DUNE2_V107
        if ((d->dx >> 8) && !(d->dx & 0x8000)) {    /* negative: read */
#else
        if (d->dx >> 8) {
#endif
            pixel(d, d->al);
            d->di = (uint16_t)(d->di + step);
            d->dx = (uint16_t)(d->dx - 0x100);
            if (--cx == 0)
                break;
            continue;
        }
        dos_cycles += 8;
        d->al = *d->src++;
        d->row_left--;
        if (d->al) {
            d->dx = (uint16_t)(d->dx + d->scale_x);
            continue;
        }
        run = *d->src++;
        dos_cycles += 14;
        d->row_left = (uint16_t)(d->row_left + 1 - run);
        d->bx = d->dx;
#ifdef DUNE2_V107
        /* The low word is added without a carry into the high word, so that
         * a negative DX is taken off. */
        product = (uint32_t)run * d->scale_x;
        product = (product & 0xffff0000u) | (uint16_t)(product + d->bx);
        on_screen = (uint16_t)(product >> 8);
#else
        product = (uint32_t)run * d->scale_x + d->bx;
        on_screen = (uint16_t)(product >> 8);
#endif
        d->dx = (uint16_t)(product & 0xff);
        d->di = (uint16_t)(d->mirrored ? d->di - on_screen : d->di + on_screen);
        cx = (uint16_t)(cx - on_screen);
        if ((int16_t)cx <= 0)
            break;
    }
    return ROW_REST;
}

/* A palette pointer that was never set (DRAW_OWN_PALETTE passed for a
 * sprite without colours; the original takes what is on the stack). */
static const uint8_t no_palette[256];

/* [2738:0130] Draw a sprite on a page, clipped to a screen window. After
 * flags follow, as they announce: DRAW_PALETTE a pointer to 16 colours;
 * DRAW_REMAP a pointer to 256 colours and a count; DRAW_DITHER a step;
 * DRAW_PRIORITY the priority; DRAW_SCALED scale x and y. The low byte of
 * flags must be 0..7.
 * DEFECT (v1.0, kept): cutting the start of a scaled row adds the part of the
 * first source pixel outside to the start fraction. v1.07 takes it off. */
void raster_draw(int16_t page, uint8_t *sprite, int16_t x_arg, int16_t y_arg,
                 int16_t window, int16_t flags_arg, ...)
{
    struct draw d = {0};
    va_list args;
    const struct Window *win;
    uint16_t flags = (uint16_t)flags_arg;
    uint16_t x = (uint16_t)x_arg, y = (uint16_t)y_arg;
    uint16_t scale_y = FULL_SCALE, y_accum = 0;
    uint16_t window_x, window_right, window_top, window_bottom;
    uint16_t sprite_flags, height, width, draw_height, draw_width, full_width;
    uint16_t decoded, ax, cx, saved, line_step, row_start;
    uint16_t skip_left, skip_right;
    const uint8_t *src, *source_row = NULL;

    if (sprite == NULL)
        return;
    if (sprite[0] & SPRITE_HAS_PALETTE)
        flags |= DRAW_OWN_PALETTE;
    d.palette = no_palette;

    va_start(args, flags_arg);
    if (flags & DRAW_PALETTE)
        d.palette = va_arg(args, const uint8_t *);
    if (flags & DRAW_REMAP) {
        d.remap = va_arg(args, const uint8_t *);
        d.remap_count = (uint16_t)va_arg(args, int);
        if (d.remap_count == 0)
            flags &= (uint16_t)~DRAW_REMAP;
    }
    if (flags & DRAW_WOBBLE) {
        sprite_wobble_index = (uint16_t)((sprite_wobble_index
                                          + SPRITE_MUTATE_WOBBLE) & 0x0f);
        sprite_wobble_distance = wobble_offsets[sprite_wobble_index >> 1];
        sprite_dither_fraction = 0;
        sprite_dither_step = 0x100;
    }
    if (flags & DRAW_DITHER)
        sprite_dither_step = (uint16_t)va_arg(args, int);
    if (flags & DRAW_PRIORITY)
        d.priority = (uint8_t)va_arg(args, int);
    if (flags & DRAW_SCALED) {
        d.scale_x = (uint16_t)va_arg(args, int);
        scale_y = (uint16_t)va_arg(args, int);
    }
    va_end(args);

    d.mirrored = flags & DRAW_MIRROR;
    d.scaled = flags & DRAW_SCALED;
    d.pixel = flags >> 8 & 0x0f;
    d.pixel_cycles = pixel_cycles(&d);
    dos_cycles += 195;
    d.page = resource_slot_even((uint16_t)page);

    win = &screen_windows[(uint16_t)window & 0x0fff];
    window_x = (uint16_t)((uint16_t)win->x << 3);
    d.di = window_x;
    if (!(flags & DRAW_IN_WINDOW))
        x = (uint16_t)(x - window_x);
    window_right = (uint16_t)((uint16_t)win->width << 3);
    window_top = (uint16_t)win->y;
    if (flags & DRAW_IN_WINDOW)
        y = (uint16_t)(y + window_top);
    window_bottom = (uint16_t)(window_top + (uint16_t)win->height);

    /* The header. */
    sprite_flags = word_at(sprite);
    height = sprite[2];
    if (flags & DRAW_SCALED) {
        height = (uint16_t)((uint32_t)height * scale_y >> 8);
        if (height == 0)
            return;
    }
    if (flags & DRAW_CENTRED)
        y = (uint16_t)(y - (height >> 1));
    draw_height = height;

    width = word_at(sprite + 3);
    {
        uint16_t source_width = width;

        if (flags & DRAW_SCALED) {
            width = (uint16_t)((uint32_t)width * d.scale_x >> 8);
            if (width == 0)
                return;
        }
        if (flags & DRAW_CENTRED)
            x = (uint16_t)(x - (width >> 1));
        draw_width = full_width = width;

        decoded = word_at(sprite + 8);
        src = sprite + 10;
        if ((sprite_flags & SPRITE_HAS_PALETTE) && !(flags & DRAW_PALETTE))
            d.palette = src;
        if (flags & DRAW_OWN_PALETTE)
            src += 16;
        if (!(sprite_flags & SPRITE_NOT_PACKED)) {
            resource_decode4(src, sprite_scratch, decoded);
            src = sprite_scratch;
        }
        d.src = src;
        width = source_width;           /* from here the source width */
    }

    /* Rows in front of the window: ax is the distance of the first row
     * drawn from the edge it starts at. */
    if (flags & DRAW_UPSIDE_DOWN)
        ax = (uint16_t)(window_bottom - y - draw_height);
    else
        ax = (uint16_t)(y - window_top);
    if ((int16_t)ax < 0) {
        int left = (int16_t)draw_height + (int16_t)ax;

        draw_height = (uint16_t)(draw_height + ax);
        if (left <= 0)
            return;
        saved = (uint16_t)(0 - ax);
        /* Read over source rows until that many screen rows are used. */
        for (;;) {
            int rest;

            d.x_fraction = 0;
            source_row = d.src;
            d.row_left = width;
            d.dx = 0;
            skip_rest(&d, width);
            y_accum = (uint16_t)(y_accum + scale_y);
            if (!(y_accum & 0xff00))
                continue;
            ax = y_accum >> 8;
            y_accum &= 0x00ff;
            rest = (int16_t)saved - (int)ax;
            saved = (uint16_t)(saved - ax);
            if (rest > 0)
                continue;
            if (saved & 0x8000) {
                /* This source row reaches into the window. */
                d.src = source_row;
                saved = (uint16_t)(0 - saved);
                y_accum = (uint16_t)(y_accum + ((saved & 0xff) << 8));
            }
            break;
        }
        if (!(flags & DRAW_UPSIDE_DOWN))
            y = window_top;
    }

    /* Rows behind the window. */
    if (flags & DRAW_UPSIDE_DOWN)
        ax = (uint16_t)((uint16_t)(y + draw_height) - window_top);
    else
        ax = (uint16_t)(window_bottom - y);
    if ((int16_t)ax <= 0)
        return;
    if (ax < draw_height) {
        draw_height = ax;
        if (flags & DRAW_UPSIDE_DOWN)
            y = window_top;
    }

    /* Columns left and right of the window. */
    skip_left = 0;
    if (x & 0x8000) {
        draw_width = (uint16_t)(draw_width + x);
        skip_left = (uint16_t)(0 - x);
        if (skip_left >= full_width)
            return;
        x = 0;
    }
    skip_right = 0;
    ax = (uint16_t)(window_right - x);
    if ((int16_t)ax <= 0)
        return;
    if (ax < draw_width) {
        draw_width = ax;
        skip_right = (uint16_t)(full_width - skip_left - draw_width);
    }

    line_step = SCREEN_WIDTH;
    if (flags & DRAW_UPSIDE_DOWN) {
        line_step = (uint16_t)-SCREEN_WIDTH;
        ax = (uint16_t)(y + draw_height - 1);
    } else {
        ax = y;
    }
    d.bx = (uint16_t)(ax << 1);
    d.di = (uint16_t)(d.di + page_row_offsets[d.bx >> 1] + x);
    row_start = d.di;

    if (flags & DRAW_MIRROR) {
        uint16_t swap = skip_left;

        skip_left = skip_right;
        skip_right = swap;
        d.di = (uint16_t)(d.di + draw_width - 1);
        row_start = (uint16_t)(row_start + draw_width - 1);
    }
    if (flags & DRAW_SCALED) {
        uint32_t fixed = (uint32_t)skip_left << 8;

        skip_right = 0;
        /* A quotient over 16 bits is a divide error in DOS; skip_left
         * below the scaled width cannot give one. */
#ifdef DUNE2_V107
        d.skip_screen = skip_left;
        d.x_fraction = (uint16_t)(0 - fixed % d.scale_x);
#else
        d.x_fraction = (uint16_t)(fixed % d.scale_x);
#endif
        skip_left = (uint16_t)(fixed / d.scale_x);
#ifdef DUNE2_V107
        d.skip_left = skip_left;
#endif
    }

    /* The rows. y_accum high byte: screen rows left of the source row. */
    for (;;) {
        if (!(y_accum & 0xff00)) {
            for (;;) {
                d.dx = 0;
                y_accum = (uint16_t)(y_accum + scale_y);
                if (y_accum & 0xff00)
                    break;
#ifdef DUNE2_V107
                d.row_left = width;
#endif
                skip_rest(&d, width);   /* scaled away */
            }
            source_row = d.src;
        } else {
            d.src = source_row;
        }

        d.row_left = width;
        d.dx = 0;
        d.al = 0;
#ifdef DUNE2_V107
        cx = skip(&d, skip_left);       /* gives a scaled row its start */
        if (d.row_left != 0) {
#else
        cx = skip_left;
        if (cx)
            cx = skip(&d, cx);
        if (skip_left == 0 || d.row_left != 0) {
#endif
            if ((int16_t)cx + (int16_t)draw_width > 0) {
                cx = paint(&d, (uint16_t)(cx + draw_width));
            } else {
                cx = (uint16_t)(cx + draw_width);
            }
            cx = (uint16_t)(cx + skip_right);
            if (cx)
                skip_rest(&d, cx);
        }

        dos_cycles += COST_OF_A_ROW;
        row_start = (uint16_t)(row_start + line_step);
        d.di = row_start;
        if (--draw_height == 0)
            return;
        y_accum = (uint16_t)(y_accum - 0x100);
    }
}
