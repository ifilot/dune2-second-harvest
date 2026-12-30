/* The decoders of the two compressed forms of resources.
 * Replaces src/dune2/engine/files/decode.asm [2A02:0002..018F].
 *
 * Every byte is read from memory at the moment the assembly reads it, so
 * a stream that overlaps its output decodes as in DOS. */
#include "decode.h"

#include "../../dos.h"
#include "../../cost.h"

#ifndef DECODE_SHORTEST_COPY
#define DECODE_SHORTEST_COPY 3
#endif

static uint16_t take_word(const uint8_t **source)
{
    uint16_t low = *(*source)++;
    return (uint16_t)(low | (uint16_t)(*(*source)++ << 8));
}

/* [2A02:0002] Format 4 ("format 80"). Returns the bytes written, at most
 * limit; a command that would pass the limit is cut short.
 *
 * The DOS routine normalizes both pointers and then stays in one segment
 * each: the target offsets here are offsets of that segment, whose base is
 * the pointer less its offset in the paragraph (dos_memory is aligned to 16).
 * A back reference that leaves the segment downwards reads its far end in
 * DOS, memory the host need not have: here it gives 0. A valid stream never
 * does. A copy from a position reads whatever the target holds there, also
 * at or behind the write position. The source does not wrap at 64 KiB; no
 * stream is that long. */
uint16_t resource_decode4(const void *source, void *target, uint16_t limit)
{
    const uint8_t *in = source;
    uint16_t start = (uint16_t)((uintptr_t)target & 15);
    uint8_t *segment = (uint8_t *)target - start;
    uint16_t written = 0, di = start;

    dos_cycles += 60;

    while (written != limit) {
        uint16_t room = (uint16_t)(limit - written);
        uint16_t count, position, distance;
        uint8_t command = *in++;
        uint16_t before = written;

        if (!(command & 0x80)) {
            /* 0cccpppp pppppppp: copy from p bytes back. */
            count = (uint16_t)((command >> 4) + DECODE_SHORTEST_COPY);
            if (count > room) count = room;
            distance = (uint16_t)((command & 0x0f) << 8 | *in++);
            position = (uint16_t)(di - distance);
            written = (uint16_t)(written + count);
            while (count--) {
                segment[di] = position <= di ? segment[position] : 0;
                di++;
                position++;
            }
        } else if (!(command & 0x40)) {
            /* 10cccccc: the end, or literal bytes. */
            if (command == 0x80) break;
            count = command & 0x3f;
            if (count > room) count = room;
            written = (uint16_t)(written + count);
            while (count--) segment[di++] = *in++;
        } else if (command == 0xfe) {
            uint8_t value;
            count = take_word(&in);
            value = *in++;
            if (count > room) count = room;
            written = (uint16_t)(written + count);
            while (count--) segment[di++] = value;
        } else {
            /* 11cccccc pos, and FFh count pos: copy from a position. */
            count = (uint16_t)((command & 0x3f) + DECODE_SHORTEST_COPY);
            if (command == 0xff) count = take_word(&in);
            position = (uint16_t)(start + take_word(&in));
            if (count > room) count = room;
            written = (uint16_t)(written + count);
            while (count--) segment[di++] = segment[position++];
        }
        dos_cycles += ((command & 0xc0) == 0x80 ? 20u : 26u) +
                      (uint16_t)(written - before);
    }
    return written;
}

/* [2A02:0102] Format 3, runs alone. Returns the sum of the run lengths.
 * The source offset wraps at 64 KiB; the target moves through segments
 * and is normalized before each run, inside which the offset wraps.
 * ORIGINAL: a run that passes the length makes the count wrap round, and
 * the routine does not stop. */
uint16_t resource_decode3(uint16_t source_segment, uint16_t target_segment)
{
    const uint8_t *in = dos_mk_fp(source_segment, 0);
    uint8_t *out = dos_mk_fp(target_segment, 0);
    uint32_t left, paragraphs = 0;      /* ES, from the start */
    uint16_t si = 2, di = 0, written = 0;

#define TAKE() in[si++]
    left = TAKE();
    left |= (uint32_t)TAKE() << 8;
    left |= (uint32_t)TAKE() << 16;
    left |= (uint32_t)TAKE() << 24;
    {
        uint16_t skip = TAKE();
        skip |= (uint16_t)(TAKE() << 8);
        si = (uint16_t)(si + skip);
    }
    do {
        uint16_t count = TAKE();
        int literal = 0;

        if (count == 0) {
            count = (uint16_t)(TAKE() << 8);    /* high byte first */
            count |= TAKE();
        } else if (count & 0x80) {
            count = (uint16_t)(0x100 - count);
        } else {
            literal = 1;
        }
        if (literal) written = (uint16_t)(written + count);
        left -= count;
        dos_cycles += literal ? 32u + (count >> 1) : 30u + count;
        paragraphs += di >> 4;
        di &= 0x0f;
        if (literal) {
            /* Words, then the odd byte, as REP MOVSW and REP MOVSB. */
            uint16_t words = count >> 1;
            while (words--) {
                uint8_t low = TAKE(), high = TAKE();
                out[paragraphs * 16 + di++] = low;
                out[paragraphs * 16 + di++] = high;
            }
            if (count & 1) out[paragraphs * 16 + di++] = TAKE();
        } else {
            uint8_t value = TAKE();
            written = (uint16_t)(written + count);
            while (count--) out[paragraphs * 16 + di++] = value;
        }
    } while (left != 0);
#undef TAKE
    return written;
}
