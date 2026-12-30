/* Block services and the decoder of the XOR/copy delta streams of the
 * animations. Replaces src/dune2/scenes/delta.asm [290D:0008..02D8].
 * The commands of a stream are listed in that file.
 *
 * Offsets into the stream and into the destination are 16 bits and wrap, as
 * in DOS, where each pointer is normalized first: the segment base is the
 * pointer less its offset in the paragraph. dos_memory is aligned to 16, so
 * that offset is the low four bits of the host pointer.
 * _wsa_delta_normalize and the two row decoders have register entries and
 * no caller outside this file; they are not exported. */
#include "delta.h"

#include "../cost.h"

#ifndef DELTA_ROW_BYTES
#define DELTA_ROW_BYTES 320
#endif

/* farptr.h. */
void *dos_mk_fp(uint16_t segment, uint16_t offset);

#define PARAGRAPH(p) ((uint16_t)((uintptr_t)(p) & 15))

/* [290D:0008] Despite the name a copy from the first block to the second,
 * upwards, offsets wrapping in their segments. */
void memory_swap(uint16_t first_segment, uint16_t first_off,
                 uint16_t second_segment, uint16_t second_off, uint16_t count)
{
    const uint8_t *first = dos_mk_fp(first_segment, 0);
    uint8_t *second = dos_mk_fp(second_segment, 0);

    dos_cycles += 28 + 4u * count;
    while (count--) second[second_off++] = first[first_off++];
}

/* [290D:0030] Copy inside one segment; the direction is chosen from the
 * two offsets, then each pointer is normalized. */
void memory_move(uint16_t segment, uint16_t source, uint16_t target,
                 uint16_t count)
{
    uint8_t *base = dos_mk_fp(segment, 0);
    uint8_t *from = base + (source & 0xfff0);
    uint8_t *to = base + (target & 0xfff0);
    uint16_t si = source & 0x0f, di = target & 0x0f;

    dos_cycles += 85 + count;

    if (target <= source) {
        while (count--) to[di++] = from[si++];
    } else {
        si = (uint16_t)(si + count - 1);
        di = (uint16_t)(di + count - 1);
        while (count--) to[di--] = from[si--];
    }
}

/* Where the next byte of the destination is: one run of bytes, or rows of
 * width bytes that lie 320 apart. */
struct place {
    uint8_t *base;
    uint16_t di, dx, width, row;
    int rows, store;
};

static void put(struct place *at, uint8_t value)
{
    if (at->store)
        at->base[at->di] = value;
    else
        at->base[at->di] ^= value;
    at->di++;
    /* row_advance: at the width, the start of the next row. */
    if (at->rows && ++at->dx == at->width) {
        at->dx = 0;
        at->row = (uint16_t)(at->row + DELTA_ROW_BYTES);
        at->di = at->row;
    }
}

/* row_skip. A width of 0 never ends here, as in DOS. */
static void skip(struct place *at, uint16_t count)
{
    dos_cycles += at->rows ? 12 : 8;
    at->di = (uint16_t)(at->di + count);
    if (!at->rows) return;
    at->dx = (uint16_t)(at->dx + count);
    while (at->dx >= at->width) {
        dos_cycles += 8;
        at->dx = (uint16_t)(at->dx - at->width);
        at->row = (uint16_t)(at->row + DELTA_ROW_BYTES);
        at->di = (uint16_t)(at->row + at->dx);
    }
}

/* ORIGINAL: the stream is not checked; a count of 0 in a repeat or long
 * command runs its loop 65536 times. */
static void decode(struct place *at, const uint8_t *in)
{
    uint16_t si = PARAGRAPH(in);

    in -= si;
    dos_cycles += 90;
    for (;;) {
        uint32_t count;
        uint8_t command = in[si++], value;
        int literal = 0;

        if (command == 0) {
            count = in[si++];
            value = 0;
        } else if (!(command & 0x80)) {
            count = command;
            literal = 1;
        } else if (command != 0x80) {
            skip(at, command - 0x80);
            continue;
        } else {
            uint16_t word = in[si++];
            word |= (uint16_t)(in[si++] << 8);
            if (word == 0) return;
            if (!(word & 0x8000)) {
                skip(at, word);
                continue;
            }
            count = word & 0x3fff;
            literal = !(word & 0x4000);
        }
        if (count == 0) count = 0x10000;
        dos_cycles += 10 + count * (at->rows ? 7 : 4 - !literal);
        if (literal) {
            while (count--) put(at, in[si++]);
        } else {
            value = in[si++];
            while (count--) put(at, value);
        }
    }
}

/* [290D:00B9] XOR the stream into a block that is one run of bytes. */
void wsa_delta_xor(void *destination, void *source)
{
    uint16_t di = PARAGRAPH(destination);
    struct place at = {(uint8_t *)destination - di, di, 0, 0, di, 0, 0};

    decode(&at, source);
}

/* [290D:02A1] Apply the stream to a picture width bytes wide in rows of
 * 320: copy = 0 XORs, anything else stores. */
void wsa_delta_page(void *destination, void *source, uint16_t width,
                    int16_t copy)
{
    uint16_t di = PARAGRAPH(destination);
    struct place at = {(uint8_t *)destination - di, di, 0, width, di, 1,
                       copy != 0};

    decode(&at, source);
}
