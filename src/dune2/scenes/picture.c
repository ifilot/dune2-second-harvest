/* Loading of pictures: FORM files of type ILBM (bit planes) or PBM (a
 * byte for each pixel) of 320 by 200, converted into the layout the caller
 * asks for. A file that is no FORM is left to resource_load_packed. All
 * pictures in the archives of v1.0 are of that other kind, so the game
 * never comes to the part for FORM files.
 *
 * Segment 32C9 (overlay, directory row 197), 0000..0692, one original
 * source file; the names are assigned, not historical. No data of its own.
 *
 * Main data: two resource slots of the caller, one for the unpacked rows
 * and one for the result.
 *
 * How the routines relate: picture_load reads and unpacks the file and
 * then calls one of the three converters.
 *
 * Build: -ml -i64. */
#include <string.h>
#include "dune2.h"

/* EXACT: the order of first declaration is the order of the overlay
 * entries. */
int far picture_load(const char far *name, int source_slot, int target_slot,
                     void far *palette, int mode);
void far picture_interleave(int source_slot, int target_slot, int planes);
void far picture_deinterleave(int source_slot, int target_slot, int planes);

/* The data of the BMHD chunk, 20 bytes; words come high byte first. */
struct Dune2PictureHeader {
    int width, height, x, y;
    signed char planes;
    unsigned char masking, compression, pad;
    unsigned transparent;
    unsigned char x_aspect, y_aspect;
    int page_width, page_height;
};
static void far picture_unpack_pixels(int, int, int);

#include "g_saves.h"
#include "g_scenes.h"
#include "e_data.h"
#include "e_video.h"
#include "e_files.h"
#include "e_memory.h"

/* The other tags of a picture file. */
#define TAG_ILBM 0x4d424c49UL
#define TAG_PBM 0x204d4250UL /* "PBM " */
#define TAG_BMHD 0x44484d42UL
#define TAG_CMAP 0x50414d43UL
#define TAG_BODY 0x59444f42UL

#define PICTURE_WIDTH 320
#define PICTURE_HEIGHT 200
#define PICTURE_BYTES 64000UL /* a byte for each pixel */
#define ROW_BYTES 40          /* one row of one bit plane */
#define PLANE_BYTES 8000      /* one bit plane of the picture */

#define MASKING_PLANE 1        /* header.masking: rows have a mask plane */
#define COMPRESSION_BYTE_RUN 1 /* header.compression: run lengths */

/* The mode of picture_load; any other value counts as PICTURE_PIXELS. */
#define PICTURE_PLANES 0 /* the bit planes, one after the other */
#define PICTURE_PIXELS 1 /* a byte for each pixel */

/* [32C9:0000] Make bytes per pixel out of rows that hold one row of each bit
 * plane after the other. */
void far picture_interleave(int source_slot, int target_slot, int planes)
{
    unsigned char far *source, *target;
    int row, column, pixel;
    unsigned char plane_bytes[8], value;
    register int plane, count = planes;
    source = resource_slot(source_slot);
    target = resource_slot(target_slot);
    memset(plane_bytes, 0, 8);
    for (row = 0; row < PICTURE_HEIGHT; row++) {
        for (column = 0; column < ROW_BYTES; column++) {
            /* A byte of each plane makes eight pixels; the high bit is the
             * left one, plane 0 the low bit of the pixel. */
            for (plane = 0; plane < count; plane++)
                plane_bytes[plane] = source[plane * ROW_BYTES];
            source++;
            for (pixel = 0; pixel < 8; pixel++) {
                value = 0;
                for (plane = count - 1; plane >= 0; plane--) {
                    value <<= 1;
                    if (plane_bytes[plane] & 128) value |= 1;
                    plane_bytes[plane] <<= 1;
                }
                *target++ = value;
            }
        }
        source += (count - 1) * ROW_BYTES;
    }
}

/* [32C9:00C9] Take the same rows apart into one plane after the other,
 * PLANE_BYTES each. */
void far picture_deinterleave(int source_slot, int target_slot, int planes)
{
    unsigned char far *source, *target;
    register int plane, row;
    source = resource_slot(source_slot);
    target = resource_slot(target_slot);
    for (row = 0; row < PICTURE_HEIGHT; row++) {
        for (plane = 0; plane < planes; plane++) {
            memory_copy(source, target + plane * PLANE_BYTES, ROW_BYTES);
            source += ROW_BYTES;
        }
        target += ROW_BYTES;
    }
}

/* [32C9:0137] Make bit planes out of bytes per pixel. All eight planes,
 * 64000 bytes, are cleared first. */
static void far picture_unpack_pixels(int source_slot, int target_slot,
                                      int planes)
{
    int pixel, plane;
    unsigned char far *target, *source;
    unsigned char value;
    register int row;
    target = resource_slot(target_slot);
    source = resource_slot(source_slot);
    memset(target, 0, 4 * PLANE_BYTES); /* EXACT: in two halves */
    memset(target + 4 * PLANE_BYTES, 0, 4 * PLANE_BYTES);
    for (row = 0; row < PICTURE_HEIGHT; row++) {
        for (pixel = 0; pixel < PICTURE_WIDTH; pixel++) {
            value = *source++;
            for (plane = 0; plane < planes; plane++)
                if (value & (1 << plane))
                    target[plane * (long)PLANE_BYTES + (pixel >> 3)] |=
                        128 >> (pixel & 7);
        }
        target += ROW_BYTES;
    }
}

/* [32C9:020F] Load a picture and its palette.
 *
 *   source_slot  slot for the unpacked rows of the file
 *   target_slot  slot for the file data and then for the result
 *   palette      receives the colours, or null
 *   mode         PICTURE_PLANES or PICTURE_PIXELS
 *   returns      the number of bit planes; 0 if the file cannot be opened
 *                or is not understood. A file without a BODY chunk gives
 *                the number of planes too, but no picture
 *
 * The colours are only stored in graphics_mode 3, else palette is left as
 * it is: for PICTURE_PIXELS 6 bits for each part, three bytes a colour; for
 * PICTURE_PLANES 4 bits, two bytes a colour.
 *
 * ORIGINAL: the two bytes of the aspect in the header are swapped like
 * words, which makes them 0. Nothing reads them.
 * DEFECT: the returns on an unknown type or header leave the file open. */
int far picture_load(const char far *name, int source_slot, int target_slot,
                     void far *palette, int mode)
{
    int handle;
    unsigned long magic;
    int packed;
    unsigned char far *source, *target;
    signed char control;
    int count, palette_size;
    unsigned char far *allocated;
    unsigned char combined;
    unsigned char far *palette_source, *palette_target;
    struct Dune2PictureHeader header;
    register int remaining, row;
    /* What kind of file is it? */
    handle = file_open(name, FILE_READ);
    if (handle == -1) return 0;
    file_read(handle, &magic, 4UL);
    file_close(handle);
    if (magic != CHUNK_FORM) {
        /* Not a FORM: the bytes unpacked give the number of planes. */
        return (int)resource_load_packed(name, source_slot, target_slot,
                                         graphics_mode == GRAPHICS_MGA
                                             ? palette
                                             : 0) /
               PLANE_BYTES;
        goto result; /* EXACT: never reached */
    }
    /* A FORM: its type and the header of the picture. */
    handle = chunk_open(name);
    if (handle == -1) return 0;
    file_read(handle, &magic, 4UL);
    if (magic == TAG_ILBM) /* packed: a byte for each pixel */
        packed = 0;
    else if (magic == TAG_PBM)
        packed = 1;
    else
        return 0;
    if (chunk_read(handle, TAG_BMHD, &header, 20UL)) {
        header.width = word_swap_bytes(header.width);
        header.height = word_swap_bytes(header.height);
        header.x = word_swap_bytes(header.x);
        header.y = word_swap_bytes(header.y);
        header.x_aspect = word_swap_bytes(header.x_aspect);
        header.y_aspect = word_swap_bytes(header.y_aspect);
        header.page_width = word_swap_bytes(header.page_width);
        header.page_height = word_swap_bytes(header.page_height);
        if (header.masking > 2) return 0;
        if (header.compression > COMPRESSION_BYTE_RUN) return 0;
    } else
        return 0;
    /* The colours. */
    if (palette) {
        palette_size = (1 << header.planes) * 3;
        allocated = memory_allocate(palette_size, MEMORY_CLEAR);
        palette_source = allocated;
        palette_target = palette;
        palette_size = chunk_read(handle, TAG_CMAP, allocated,
                                  (long)palette_size);
        if (palette_size != 0 && graphics_mode == GRAPHICS_MGA) {
            switch (mode) {
            case PICTURE_PIXELS:
            default:
                for (row = 0; row < palette_size; row++)
                    *palette_target++ = *palette_source++ >> 2;
                break;
            case PICTURE_PLANES:
                /* Red, then green and blue in one byte. */
                for (row = 0; row < palette_size; row += 3) {
                    *palette_target++ = *palette_source++ >> 4;
                    combined = *palette_source++ & 240;
                    combined += *palette_source++ >> 4;
                    *palette_target++ = combined;
                }
                break;
            }
        }
        memory_release(allocated);
    }
    /* Read the body into target_slot and unpack it, row by row, into
     * source_slot: the names target and source are those of the unpacking.
     * A mask plane is the last one of a row. */
    target = resource_slot(source_slot);
    source = resource_slot(target_slot);
    if (!chunk_read(handle, TAG_BODY, source, page_sizes[target_slot]))
        goto finish;
    for (row = 0; row < header.height; row++) {
        remaining = header.planes * (header.width >> 3);
        if (header.masking == MASKING_PLANE) remaining += header.width >> 3;
        if (header.compression == COMPRESSION_BYTE_RUN) {
            while (remaining) {
                control = *source++;
                if (control == -128) continue;
                /* n >= 0: n + 1 bytes follow. n < 0: the next byte, -n + 1
                 * times. A run is dropped when no more than the mask is
                 * left of the row. */
                if (control >= 0) {
                    count = control + 1;
                    /* EXACT: the second test of masking. */
                    if (header.masking != MASKING_PLANE ||
                        (header.masking == MASKING_PLANE &&
                         (header.width >> 3) < remaining)) {
                        memcpy(target, source, count);
                        target += count;
                    }
                    remaining -= count;
                    source += count;
                } else {
                    count = -control + 1;
                    control = *source++;
                    if (header.masking != MASKING_PLANE ||
                        (header.masking == MASKING_PLANE &&
                         (header.width >> 3) < remaining)) {
                        memset(target, control, count);
                        target += count;
                    }
                    remaining -= count;
                }
            }
        } else {
            /* DEFECT: here the mask plane is copied with the rest. */
            memcpy(target, source, remaining);
            target += remaining;
            source += remaining;
        }
    }
    /* Bring the rows into the layout that was asked for. */
    switch (mode) {
    case PICTURE_PIXELS:
    default:
        if (packed == 0)
            picture_interleave(source_slot, target_slot, header.planes);
        else
            memory_copy(resource_slot(source_slot), resource_slot(target_slot),
                        PICTURE_BYTES);
        break;
    case PICTURE_PLANES:
        if (packed == 0)
            picture_deinterleave(source_slot, target_slot, header.planes);
        else
            picture_unpack_pixels(source_slot, target_slot, header.planes);
        break;
    }
finish:
    chunk_close(handle);
result:
    return header.planes;
}
