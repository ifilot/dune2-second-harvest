/* Palette output to the DAC and one colour step. Replaces
 * src/dune2/engine/video/palstep.asm, resident segment 29D1, data
 * DS:67B2. The ports go through dos_inportb and dos_outportb; 3DAh must
 * change its bit 3 as it is read, or palette_transfer does not return. */
#include "../../dos.h"

#define PALETTE_BYTES   0x300
#define CHUNK_BYTES     0x102       /* 86 colours for each retrace */
#define DAC_INDEX       0x3c8
#define DAC_DATA        0x3c9
#define INPUT_STATUS    0x3da
#define RETRACE_BIT     0x08

#ifndef PALSTEP_MUTATE_CHUNK
#define PALSTEP_MUTATE_CHUNK CHUNK_BYTES    /* -D for the rejection check */
#endif

/* [DS:67B2] The colours last sent: 768 words of 00FFh in the original, of
 * which only the first 768 bytes are used. */
#define P8 0xff, 0, 0xff, 0, 0xff, 0, 0xff, 0
#define P64 P8, P8, P8, P8, P8, P8, P8, P8
#define P256 P64, P64, P64, P64
uint8_t mode3_palette_cache[PALETTE_BYTES] = {P256, P256, P256};

/* [29D1:0008] Send the colours that differ from the cache, up to 86 in
 * one go from the first that differs. first and last are not read. */
void palette_transfer(const uint8_t *palette, int16_t first, int16_t last)
{
    uint8_t wanted = (uint8_t)((retrace_status & 1) << 3);
    uint16_t at = 0, remaining = PALETTE_BYTES;

    (void)first;
    (void)last;
    do {
        uint16_t count = remaining, bytes, colours, over;

        while (count && palette[at] == mode3_palette_cache[at]) {
            at++;
            count--;
        }
        if (!count)
            return;
        /* count: bytes from the one that differs on */
        colours = (uint16_t)((count + 2) / 3);
        over = (uint16_t)(colours * 3 - count);   /* bytes in front of it */
        bytes = (uint16_t)(colours * 3);
        remaining = 0;
        if (bytes > PALSTEP_MUTATE_CHUNK) {
            remaining = (uint16_t)(bytes - PALSTEP_MUTATE_CHUNK);
            bytes = PALSTEP_MUTATE_CHUNK;
        }
        at = (uint16_t)(at - over);
        dos_outportb(DAC_INDEX, (uint8_t)(0x100 - colours));
        while (((dos_inportb(INPUT_STATUS) & RETRACE_BIT) ^ wanted) == 0)
            ;
        while (((dos_inportb(INPUT_STATUS) & RETRACE_BIT) ^ wanted) != 0)
            ;
        do {
            uint8_t value = palette[at];

            mode3_palette_cache[at] = value;
            at++;
            dos_outportb(DAC_DATA, value);
        } while (--bytes);
    } while (remaining);
}

/* [29D1:00A4] Move each component of colour number color one step toward
 * colour number goal of the same palette. Returns 1 if any differed. */
int16_t palette_step_color(uint8_t *palette, int16_t color, int16_t goal)
{
    uint8_t *from = palette + (int16_t)(uint16_t)(color * 3);
    uint8_t *to = palette + (int16_t)(uint16_t)(goal * 3);
    int16_t changed = 0;
    int i;

    for (i = 0; i < 3; i++) {
        uint8_t want = to[i], have = from[i];

        if (want == have)
            continue;
        changed = 1;
        from[i] = (uint8_t)(want < have ? have - 1 : have + 1);
    }
    return changed;
}
