/* The player of WSA animations: a file holds the frames of an animation as
 * differences from the frame before, and these routines open it, step to a
 * frame in either direction and draw it. The cut scenes (sequence.c), the
 * mentat screens, the factory window, the radar and the titles use it.
 *
 * FBOV row 214, stub segment 332A, 0000..09C8. One original source file;
 * the names are assigned, not historical.
 *
 * Main data
 *   WsaRecord   33 bytes at the start of the playback buffer that
 *               wsa_open returns as the handle of the animation
 *
 * The buffer holds the record, then, if the animation is buffered, its
 * picture of width * height bytes, then the frame data area. Into the
 * start of that area a difference is unpacked (resource_decode4); its
 * packed form is read from the end of the area. If the buffer is large
 * enough, the table of file offsets and the packed frames follow the area.
 *
 * The file: a header of frame count, width, height and size of the record
 * with its work area (four words; the top bit of the count is a flag),
 * v1.07: a word of flags, bit 0 for a file with a palette of its own,
 * then frame count + 2 long file offsets, v1.07: the palette, if
 * the file has one, then the packed differences. The offsets do not count
 * the palette.
 * Difference 0 makes frame 0 from an empty picture, difference n makes
 * frame n from frame n - 1, and the last one (number frame count) makes
 * frame 0 from the last frame. They are applied by XOR, so that each also
 * steps backwards.
 *
 * How the routines relate
 *   wsa_open, then wsa_display for each frame wanted, then wsa_close.
 *   wsa_display walks from the present frame to the wanted one with
 *   wsa_decode_frame, which takes the packed bytes from the buffer
 *   (wsa_frame_offset) or from the file (wsa_read_frame_offset).
 *
 * Build: bcc -ml. */
#include <dos.h>
#include <string.h>
#include "dune2.h"

/* WsaRecord.flags. */
#define WSA_CALLER_BUFFER 0x01 /* the buffer is the caller's */
#define WSA_OWN_BUFFER 0x02    /* wsa_open allocated it */
#define WSA_FROM_FILE 0x04     /* each frame is read from the file */
#define WSA_IN_MEMORY 0x08     /* the frames are in the buffer */
#define WSA_BUFFERED 0x10      /* frames are built in a picture of the
                                * buffer, not on the screen page */
#define WSA_NO_LOOP 0x20       /* no difference from last frame to first */
#define WSA_NO_FIRST 0x40      /* no difference 0: frame 0 is what is
                                * there already */
#define WSA_HEADER_BIT 0x80    /* the top bit of the frame count was set;
                                * no reader here */
/* v1.07: the flags are a word, for this one. */
#define WSA_HAS_PALETTE 0x100  /* the file has a palette of its own */

/* v1.07: the header of a file is 10 bytes, 8 in v1.0; the last word has
 * the flags. */
#define WSA_FILE_HEADER 10
#define WSA_FILE_PALETTE 1     /* a palette follows the offsets */

/* The record at the start of a playback buffer. v1.07: 33 bytes, v1.0 has
 * 32. */
struct WsaRecord {
    unsigned int current_frame; /* +00 frame count: none shown yet */
    unsigned int frame_count;   /* +02 */
    unsigned int width, height; /* +04 +06 */
    unsigned int data_size;     /* +08 of the frame data area */
    void far *frame_data;       /* +0A */
    void far *offset_table;     /* +0E */
    char name[13];              /* +12 of the file */
    unsigned int flags;         /* +1F WSA_... v1.07: v1.0 has a signed
                                 * char */
};

/* EXACT: these prototypes stand before the declaration headers; their order
 * is the order of the entries of the overlay (dune2.h). */
void far *far wsa_open(const char far *name, unsigned char far *buffer,
                       long capacity, int buffered,
                       unsigned char far *palette);
void far wsa_close(void far *opaque_record);
int far wsa_display(void far *opaque_record, int frame, int x, int y, int page,
                    int effect);
int far wsa_frame_count(void far *opaque_record);
void far *far wsa_add_far_offset(const void far *pointer, long amount);
unsigned long far wsa_frame_offset(const void far *offset_table,
                                   unsigned int frame);
unsigned long far wsa_read_frame_offset(int handle, unsigned int frame,
                                        int palette_size);
int far wsa_decode_frame(struct WsaRecord far *record, unsigned int frame,
                         void far *destination);

#include "g_scenes.h"
#include "e_data.h"
#include "e_video.h"
#include "e_files.h"
#include "e_memory.h"

/* [332A:0000] Open an animation and set up its playback buffer.
 *
 *   buffer     memory for it, or null to have a block allocated
 *   capacity   size of the buffer. For a null buffer: 0 takes as much as
 *              holds the whole animation, 1 the least that works, and any
 *              other value one of the two
 *   buffered   nonzero: build the frames in a picture inside the buffer
 *              and draw that; 0: change the screen page directly
 *   palette    v1.07: gets the palette of a file that has one; null: it
 *              is passed over. Every caller here gives null
 *   returns    the buffer; null if the capacity or the free memory does
 *              not suffice
 *
 * The frames are kept in memory if the capacity suffices for the whole
 * animation, and else read one by one from the file.
 *
 * ORIGINAL: neither the file handles nor the allocation are tested. */
void far *far wsa_open(const char far *name, unsigned char far *buffer,
                       long capacity, int buffered,
                       unsigned char far *palette)
{
    unsigned int palette_size;
    unsigned int frame_table_size;
    unsigned int span_low;
    long pixel_size;
    unsigned long record_data_size;
    long file_length;
    long required_size;
    long minimum_size;
    int handle;
    void far *block;
    void far *pixels;
    void far *frame_data;
    void far *compressed_input;
    struct WsaRecord far *record;
    unsigned long file_span;
    unsigned int flags;
    /* The header and the first two offsets. */
    unsigned char header[WSA_FILE_HEADER + 8];

    flags = 0;
    /* Read the header of the file and measure its parts. */
    handle = file_open(name, FILE_READ);
    file_read(handle, header, WSA_FILE_HEADER + 8);
    /* v1.07: the palette, which lies behind the offsets. */
    if (*(unsigned int *)(header + 8) & WSA_FILE_PALETTE) {
        flags |= WSA_HAS_PALETTE;
        palette_size = PALETTE_BYTES;
        if (palette) {
            file_seek(handle, *(unsigned int *)header << 2,
                      FILE_SEEK_CURRENT);
            file_read(handle, palette, PALETTE_BYTES);
        }
    } else {
        palette_size = 0;
    }
    file_length = file_seek(handle, 0L, FILE_SEEK_END);
    /* span_low: the packed size of difference 0, which is loaded by
     * itself and unpacked here. */
    if (*(unsigned long far *)(header + 10) != 0) {
        file_span = *(unsigned long far *)(header + 14) -
                    *(unsigned long far *)(header + 10);
        span_low = file_span;
    } else {
        flags |= WSA_NO_FIRST;
        span_low = 0;
    }
    file_length -= (unsigned int)(palette_size + span_low + WSA_FILE_HEADER);
    file_close(handle);

    /* How much memory: the least that works, and what the whole animation
     * needs. */
    if (buffered) {
        flags |= WSA_BUFFERED;
        /* width * height */
        pixel_size = (unsigned long)*(unsigned int *)(header + 2) *
                     *(unsigned int *)(header + 4);
    } else {
        pixel_size = 0;
    }
    record_data_size = *(unsigned int *)(header + 6);
    minimum_size = pixel_size + record_data_size;
    required_size = minimum_size + file_length;
    if (capacity > 1L && capacity < minimum_size) return 0;
    /* Take the memory, unless the caller has given it. */
    if (buffer == 0) {
        if (capacity == 0L)
            capacity = required_size;
        else if (capacity == 1L)
            capacity = minimum_size;
        else
            capacity = capacity < required_size ? minimum_size : required_size;
        if (memory_largest_free() < capacity) {
            if (memory_largest_free() < minimum_size) return 0;
            capacity = minimum_size;
        }
        buffer = memory_allocate(capacity, MEMORY_CLEAR | MEMORY_ALIGNED);
        flags |= WSA_OWN_BUFFER;
    } else {
        flags |= WSA_CALLER_BUFFER;
    }
    /* Lay out the buffer and fill in the record. */
    block = buffer;
    /* behind the record */
    pixels = wsa_add_far_offset(block, (long)sizeof(struct WsaRecord));
    frame_data = wsa_add_far_offset(pixels, pixel_size);
    if (buffered) memset(pixels, 0, pixel_size);

    if (*(unsigned int *)header & 0x8000U) {
        flags |= WSA_HEADER_BIT;
        *(unsigned int *)header &= 0x7fffU;
    }
    record = block;
    record->current_frame = record->frame_count = *(unsigned int *)header;
    record->width = *(unsigned int *)(header + 2);
    record->height = *(unsigned int *)(header + 4);
    record->frame_data = frame_data;
    /* without the record */
    record->data_size = record_data_size - sizeof(struct WsaRecord);
    strcpy(record->name, name);

    handle = file_open(name, FILE_READ);
    /* 4 bytes for each of the frame count + 2 offsets. */
    frame_table_size = (*(unsigned int *)header + 2U) << 2;
    /* Load all frames if there is room, else note that they stay in the
     * file. */
    if (capacity >= required_size) {
        record->offset_table = wsa_add_far_offset(frame_data,
                                                  record->data_size);
        file_seek(handle, (long)WSA_FILE_HEADER, FILE_SEEK_START);
        file_read(handle, record->offset_table, frame_table_size);

        /* The rest of the file after difference 0 goes behind the
         * table. */
        file_seek(handle, span_low + palette_size, FILE_SEEK_CURRENT);
        file_read(handle,
                  (char far *)(record->offset_table) + frame_table_size,
                  (unsigned long)(file_length - frame_table_size));
        /* The offset behind the last difference is 0 if there is none
         * back to the first frame. */
        if (wsa_frame_offset(record->offset_table, record->frame_count + 1U) !=
            0) {
            flags |= WSA_IN_MEMORY;
        } else {
            flags |= WSA_IN_MEMORY | WSA_NO_LOOP;
        }
    } else {
        if (wsa_read_frame_offset(handle, record->frame_count + 1U,
                                  palette_size) != 0) {
            flags |= WSA_FROM_FILE;
        } else {
            flags |= WSA_FROM_FILE | WSA_NO_LOOP;
        }
    }
    /* Read difference 0 to the end of the area and unpack it to the
     * start; wsa_display applies it at its first call. */
    compressed_input = wsa_add_far_offset(
        frame_data, (unsigned int)(record->data_size - span_low));
    file_seek(handle, (unsigned int)(frame_table_size + palette_size +
                                     WSA_FILE_HEADER),
              FILE_SEEK_START);
    file_read(handle, compressed_input, span_low);
    file_close(handle);
    resource_decode4(compressed_input, frame_data, record->data_size);
    record->flags = flags;
    return buffer;
}

/* [332A:041E] End an animation: release the buffer if wsa_open allocated
 * it. A null handle is accepted. */
void far wsa_close(void far *opaque_record)
{
    struct WsaRecord far *record;
    record = (struct WsaRecord far *)opaque_record;
    if (opaque_record) {
        if (record->flags & WSA_OWN_BUFFER) memory_release(opaque_record);
    }
}

/* [332A:0453] Bring the animation to a frame and show it. The differences
 * are applied one by one from the present frame, going the shorter way
 * round if there is a difference from the last frame to the first.
 *
 *   x, y     where on the page
 *   page     the screen page to draw on
 *   effect   for a buffered animation only, passed on to
 *            wsa_frame_placement: the top two bits choose its row mode,
 *            the low byte is its threshold
 *   returns  0 for a null handle or a frame number of the frame count or
 *            more, else 1
 *
 * ORIGINAL: the frame count is read from the record before the handle is
 * tested for null. A negative frame number is not rejected. */
int far wsa_display(void far *opaque_record, int frame, int x, int y, int page,
                    int effect)
{
    struct WsaRecord far *record;
    int count, current, distance, direction, steps, n;
    unsigned int high_extra, low_extra;
    void far *destination;
    unsigned int old_state;
    int slot_destination;

    record = (struct WsaRecord far *)opaque_record;
    count = record->frame_count;
    if (opaque_record == 0 || count <= frame) return 0;
    if (record->flags & WSA_BUFFERED) {
        destination = wsa_add_far_offset(
            record, (unsigned long)sizeof(struct WsaRecord));
        destination = memory_normalize(destination);
        slot_destination = 0;
    } else {
        destination = resource_slot_even(page);
        /* Add to the offset of the far pointer; rows are 320 bytes. */
        *((unsigned int *)&destination) += y * 320 + x;
        slot_destination = 1;
    }

    /* Nothing has been shown yet: apply difference 0, which wsa_open
     * left unpacked. */
    if (record->current_frame == count) {
        if (!(record->flags & WSA_NO_FIRST)) {
            if (slot_destination != 0) {
                /* 1: copy, do not XOR. */
                wsa_delta_page(destination, record->frame_data, record->width,
                               1);
            } else {
                wsa_delta_xor(destination, record->frame_data);
            }
        }
        record->current_frame = 0;
    }
    /* Choose the direction and the number of steps. */
    current = record->current_frame;
    distance = current - frame < 0 ? -(current - frame) : current - frame;
    direction = 1;
    if (frame > current) {
        steps = count - frame + current; /* backwards, round the end */
        if (steps < distance && !(record->flags & WSA_NO_LOOP)) {
            direction = -1;
        } else {
            steps = distance;
        }
    } else {
        steps = count - current + frame; /* forwards, round the end */
        if (steps >= distance || (record->flags & WSA_NO_LOOP)) {
            direction = -1;
            steps = distance;
        }
    }
    /* Difference n lies between frame n - 1 and frame n: going forwards
     * it is applied on reaching n, going backwards on leaving it. */
    if (direction > 0) {
        n = 0;
        while (n < steps) {
            current += direction;
            wsa_decode_frame(record, current, destination);
            if (current == count) current = 0;
            ++n;
        }
    } else {
        n = 0;
        while (n < steps) {
            if (current == 0) current = count;
            wsa_decode_frame(record, current, destination);
            current += direction;
            ++n;
        }
    }
    /* A buffered animation has changed only its own picture: draw it. */
    record->current_frame = frame;
    if (record->flags & WSA_BUFFERED) {
        old_state = page_selected;
        page_selected = page;
        /* EXACT: the mask 0xff00 in front of the shift. */
        high_extra = ((unsigned int)effect & 0xff00U) >> 14;
        low_extra = effect & 0xff;
        /* 0: clip to screen window 0. */
        wsa_frame_placement(x, y, record->width, record->height, 0, high_extra,
                            FP_OFF(destination), FP_SEG(destination),
                            low_extra);
        page_selected = old_state;
    }
    return 1;
}

/* [332A:069E] The number of frames of an animation, 0 for a null
 * handle. */
int far wsa_frame_count(void far *opaque_record)
{
    struct WsaRecord far *record;
    if (opaque_record == 0) return 0;
    record = (struct WsaRecord far *)opaque_record;
    return record->frame_count;
}

/* v1.07: new. The width of an animation, 0 for a null handle. No caller
 * is known. */
int far wsa_width(void far *opaque_record)
{
    struct WsaRecord far *record;
    if (opaque_record == 0) return 0;
    record = (struct WsaRecord far *)opaque_record;
    return record->width;
}

/* v1.07: new. The height, likewise. */
int far wsa_height(void far *opaque_record)
{
    struct WsaRecord far *record;
    if (opaque_record == 0) return 0;
    record = (struct WsaRecord far *)opaque_record;
    return record->height;
}

/* v1.07: new. Not 0 if the file has a palette of its own. */
int far wsa_has_palette(void far *opaque_record)
{
    struct WsaRecord far *record;
    if (opaque_record == 0) return 0;
    record = (struct WsaRecord far *)opaque_record;
    return record->flags & WSA_HAS_PALETTE;
}

/* [332A:06C9] A far pointer advanced by a number of bytes: the whole
 * paragraphs are added to its segment, the remainder to its offset.
 *
 * ORIGINAL: an overflow of the offset is not carried into the segment. */
void far *far wsa_add_far_offset(const void far *pointer, long amount)
{
    return MK_FP(FP_SEG(pointer) + (unsigned)(amount >> 4),
                 FP_OFF(pointer) + (unsigned)(amount & 15));
}

/* [332A:06F1] Where the packed difference `frame` lies, counted from the
 * start of the table in memory: the file offset less the header
 * and difference 0, which are not kept there. 0 if the file has no such
 * difference. */
unsigned long far wsa_frame_offset(const void far *offset_table,
                                   unsigned int frame)
{
    unsigned long span;
    const unsigned long far *table;
    table = (const unsigned long far *)offset_table;
    if (table[0] != 0)
        span = table[1] - table[0];
    else
        span = 0;
    table += frame;
    /* EXACT: both returns inside the if and else. */
    if (table[0] != 0) {
        return table[0] - (span + (unsigned long)WSA_FILE_HEADER);
    } else {
        return 0;
    }
}

/* [332A:0774] The file offset of packed difference `frame`, read from the
 * table in the file; 0 if the read is short. v1.07: the size of the
 * palette is added, also to an offset of 0, so that with a palette an
 * absent difference no longer gives 0. */
unsigned long far wsa_read_frame_offset(int handle, unsigned int frame,
                                        int palette_size)
{
    unsigned long result;
    file_seek(handle, (long)((frame << 2) + WSA_FILE_HEADER), FILE_SEEK_START);
    if (file_read(handle, &result, 4UL) != 4UL) result = 0;
    result += palette_size;
    return result;
}

/* [332A:07CD] Fetch the packed difference `frame`, unpack it and apply it
 * to the picture of the buffer or to the page at `destination`. The packed
 * bytes are put at the end of the frame data area and unpacked to its
 * start.
 *
 *   returns  0 if it cannot be read from the file, else 1
 *
 * ORIGINAL: a null record is not tested. */
int far wsa_decode_frame(struct WsaRecord far *record, unsigned int frame,
                         void far *destination)
{
    const void far *copy_source;
    void far *frame_data;
    int palette_size;
    unsigned long length, first;
    int handle;

    palette_size = record->flags & WSA_HAS_PALETTE ? PALETTE_BYTES : 0;

    frame_data = record->frame_data;

    if (record->flags & WSA_IN_MEMORY) {
        first = wsa_frame_offset(record->offset_table, frame);
        length = wsa_frame_offset(record->offset_table, frame + 1) - first;
        copy_source = wsa_add_far_offset(record->offset_table, (long)first);
        frame_data = wsa_add_far_offset(frame_data,
                                        (long)(record->data_size - length));
        memory_copy(copy_source, frame_data, length);
    } else if (record->flags & WSA_FROM_FILE) {
        handle = file_open(record->name, FILE_READ);
        first = wsa_read_frame_offset(handle, frame, palette_size);
        length = wsa_read_frame_offset(handle, frame + 1, palette_size) -
                 first;
        if (first == 0 || length == 0) {
            file_close(handle);
            return 0;
        }
        file_seek(handle, (long)first, FILE_SEEK_START);
        frame_data = wsa_add_far_offset(frame_data,
                                        (long)(record->data_size - length));
        if (file_read(handle, frame_data, length) != length) {
            file_close(handle);
            return 0;
        }
        file_close(handle);
    }

    resource_decode4(frame_data, record->frame_data, record->data_size);
    if (record->flags & WSA_BUFFERED)
        wsa_delta_xor(destination, record->frame_data);
    else
        wsa_delta_page(destination, record->frame_data, record->width, 0);
    return 1;
}
