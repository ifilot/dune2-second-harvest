/* Helper for the asm block of initialize_game in src/dune2/game/gameinit.c.
 *
 * The block is lines 922..931 of gameinit.c: the BIOS service for a block of
 * colour registers, INT 10h AX=1012h, all 256 registers from palette_active.
 * The translated initialize_game keeps its own C and calls
 * gameinit_dac_load_palette(palette_active) in place of those lines.
 * The call is in adaptations.json.
 *
 * The BIOS service is replaced by its effect on the VGA DAC: for each
 * register, the index is written to port 3C8h, then the red, green and blue
 * values to port 3C9h. The values are the three bytes per register of the
 * table, as the BIOS took them.
 */
#include "../../dos.h"
#include "scriptpos.h"
#include <string.h>

/* The BIOS service for a block of colour registers: registers first ..
 * first + count - 1, from rgb (three bytes each). */
void bios_dac_block_set(uint16_t first, uint16_t count, const uint8_t *rgb)
{
    uint16_t i;

    for (i = 0; i < count; i++) {
        dos_outportb(0x3c8, (uint8_t)(first + i));
        dos_outportb(0x3c9, rgb[3 * i]);
        dos_outportb(0x3c9, rgb[3 * i + 1]);
        dos_outportb(0x3c9, rgb[3 * i + 2]);
    }
}

/* The asm block of initialize_game: all 256 colour registers from the
 * table at rgb. */
void gameinit_dac_load_palette(const uint8_t *rgb)
{
#ifdef MUTATE
    bios_dac_block_set(0, 255, rgb);
#else
    bios_dac_block_set(0, 256, rgb);
#endif
}

/* Tile row 64, the 64 tiles behind the map. In DOS they are the first 256
 * bytes of the unit pool (units 0 and 1): the game reads them at the lower
 * edge of a full-size map and a Death Hand writes them (explosn.c). Here
 * the map stands apart, with room behind it (dos_map_room, adaptation R1),
 * and this keeps the first 256 bytes of that room equal to what DOS would have there.
 *
 *   map              map_records
 *   first, second    unit records 0 and 1
 *
 * What changed in the row since the last call goes to the unit records, then
 * the row is read back from them. Call it where the game may have used the
 * row: once a pass of the game loop and before finish_load's loop.
 *
 * A DOS record is 128 bytes, a host record 136: the two pointers of its
 * script are 8 bytes each. DOS bytes 18..25, those pointers, are made of the
 * host's: seg:off of the instruction (scriptpos.h) and of unit_script in
 * DOS's DGROUP, with the port's PSP 0800h. A write to the row changes the
 * unit's instruction pointer. A write to the image pointer's bytes stays in
 * the row and does not reach the unit: DOS would run its script with a
 * damaged program.
 */
static int row64_offset(int dos)        /* in a unit record; -1: none */
{
#ifdef ROW64_BREAK
    return dos;                     /* for tests: the DOS record layout */
#endif
    if (dos < 18) return dos;
    return dos < 26 ? -1 : dos + 2 * (int)sizeof(void *) - 8;
}

#ifdef DUNE2_V107
#define UNIT_SCRIPT_AT 0x3366       /* _unit_script in DGROUP */
#define DGROUP_AT 0x3b00            /* 0800h + 10h + 32F0h */
#else
#define UNIT_SCRIPT_AT 0x349a
#define DGROUP_AT 0x3b3f            /* 0800h + 10h + 332Fh */
#endif

static void put_far(uint8_t *out, uint16_t offset, uint16_t segment)
{
    out[0] = (uint8_t)offset;
    out[1] = (uint8_t)(offset >> 8);
    out[2] = (uint8_t)segment;
    out[3] = (uint8_t)(segment >> 8);
}

/* The eight bytes at 18 of a unit's row. Those of a pointer that the game has
 * not changed since the last call are left as they are, so that what was
 * written to them is read back. */
static void row64_pointers(uint8_t *row, const uint8_t *last, uint8_t *unit,
                           const void **seen)
{
    uint16_t *instruction;
    struct ScriptImage *image;

#ifdef ROW64_POINTER_BREAK
    return;                         /* for tests: no pointer bytes */
#endif
    memcpy(&instruction, unit + 18, sizeof instruction);
    memcpy(&image, unit + 18 + sizeof instruction, sizeof image);
    if (memcmp(row, last, 4) != 0) {
        instruction = dos_mk_fp((uint16_t)(row[2] | row[3] << 8),
                                (uint16_t)(row[0] | row[1] << 8));
        memcpy(unit + 18, &instruction, sizeof instruction);
        seen[0] = instruction;
    } else if (instruction != seen[0]) {
        seen[0] = instruction;
        put_far(row, 0, 0);
        if (instruction && image && image->data) {
            uint16_t offset = script_data_offset(image);
            put_far(row,
                    (uint16_t)(offset + ((uint8_t *)instruction -
                                         (uint8_t *)image->data)),
                    dos_fp_seg((uint8_t *)image->data - offset));
        }
    }
    if (memcmp(row + 4, last + 4, 4) == 0 && image != seen[1]) {
        seen[1] = image;
        put_far(row + 4, image ? UNIT_SCRIPT_AT : 0, image ? DGROUP_AT : 0);
    }
}

void row64_sync(void *map, void *first, void *second)
{
    static uint8_t last[256];
    static const void *seen[2][2];
    uint8_t *row, *unit;
    int i, at, u;

    if (!map || !first || !second) return;
    row = (uint8_t *)map + 4096 * 4;
    for (u = 0; u < 2; u++, row += 128) {
        unit = u ? second : first;
        row64_pointers(row + 18, last + 128 * u + 18, unit, seen[u]);
        memcpy(last + 128 * u + 18, row + 18, 8);
        /* As nearly always nothing was written to the row: then it takes the
         * bytes of the unit, those in front of the pointers and those behind. */
        at = row64_offset(26);
        if (memcmp(row, last + 128 * u, 18) == 0 &&
            memcmp(row + 26, last + 128 * u + 26, 102) == 0) {
            memcpy(row, unit, 18);
            memcpy(row + 26, unit + at, 102);
            memcpy(last + 128 * u, unit, 18);
            memcpy(last + 128 * u + 26, unit + at, 102);
            continue;
        }
        for (i = 0; i < 128; i++) {
            at = row64_offset(i);
            if (at < 0) continue;
            if (row[i] != last[128 * u + i]) unit[at] = row[i];
            row[i] = last[128 * u + i] = unit[at];
        }
    }
}
