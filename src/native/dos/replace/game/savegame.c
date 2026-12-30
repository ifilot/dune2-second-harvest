/* Replacements of the functions of src/dune2/game/savegame.c that write
 * records with pointers. The other functions of savegame.c (save_info,
 * save_map, save_houses, save_word, save_long, save_byte, save_block) are
 * translated by the tool and are not here: their records have no pointers.
 *
 * Replaced (stub segment 330B): [330B:037E] save_units, [330B:0406]
 * save_structures, [330B:048B] save_teams, [330B:050C] save_pc.
 *
 * A record with a Script is 8 bytes larger on the host: Script.instruction
 * and Script.image are 8 bytes each there, 4 in the file. Everything before
 * the Script and behind the two pointers is the same, so a record is written
 * as head, instruction word, four zero bytes (the image), rest.
 *
 * DUNE2_V107 builds the v1.07 routines: there save_pc leaves a null
 * instruction null.
 *
 * SAVEGAME_BREAK is for tests/native/dos/savegame_check.py. */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../../engine/memory/farptr.h"
#include "scriptpos.h"

#pragma pack(push, 1)
struct Script {
    uint16_t *instruction;
    struct ScriptImage *image;
    uint8_t rest[45];               /* result .. detour, no pointers */
};
struct Unit { uint8_t head[0x12]; struct Script script; uint8_t tail[57]; };
struct Structure {
    uint8_t head[0x12]; struct Script script; uint8_t tail[17];
};
struct Team { uint8_t head[0x1e]; struct Script script; };
#pragma pack(pop)

/* The records in the file. */
#define UNIT_BYTES 128
#define STRUCTURE_BYTES 88
#define TEAM_BYTES 83
#define HOST(dos) ((dos) - 8 + 2 * sizeof(void *))
static_assert(sizeof(struct Unit) == HOST(UNIT_BYTES), "Unit");
static_assert(sizeof(struct Structure) == HOST(STRUCTURE_BYTES), "Structure");
static_assert(sizeof(struct Team) == HOST(TEAM_BYTES), "Team");

struct PoolSearch;
extern struct Unit *unit_first(struct PoolSearch *search, int16_t house,
                               int16_t type);
extern struct Unit *unit_next(struct PoolSearch *search);
extern struct Structure *structure_first(struct PoolSearch *search,
                                         int16_t owner, int16_t type);
extern struct Structure *structure_next(struct PoolSearch *search);
extern struct Team *team_first(struct PoolSearch *search, int16_t owner);
extern struct Team *team_next(struct PoolSearch *search);

/* [330B:050C] Replace the pointers of a script by what the file keeps: the
 * position as a word number in the data of the program script, and no
 * program script. The number is left in the pointer field.
 *
 * DEFECT: a null instruction is converted like any other. DOS then computes
 * (0 - segment:offset of data, as a long) / 2. The offset is DOS's
 * (scriptpos.h): 0 for a block of its own, 100h and more for unit_script.
 * The segment is that of data in dos_memory, so the high word differs from a
 * DOS machine that loaded the program elsewhere, as two DOS machines differ
 * from each other. load_pc takes the low word only, and that is DOS's but for
 * bit 15, the parity of the segment, which adds 64 KB and so nothing.
 */
#ifdef DUNE2_V107
/* v1.07: only a script that runs is converted. */
void save_pc(struct Script *script)
{
    int32_t value = 0;

#ifndef SAVEGAME_BREAK
    if (script->instruction)
#endif
        value = (int32_t)(((intptr_t)script->instruction -
                           (intptr_t)(script->image ? script->image->data
                                                    : NULL)) / 2);
    script->instruction = (uint16_t *)(uintptr_t)(uint32_t)value;
    script->image = NULL;
}
#else
void save_pc(struct Script *script)
{
    const uint16_t *data = script->image ? script->image->data : NULL;
    int32_t value = 0;

    if (script->instruction) {
        value = (int32_t)(((intptr_t)script->instruction - (intptr_t)data) / 2);
    } else if (data) {
        uint16_t offset = script_data_offset(script->image);
        uint32_t where = (uint32_t)dos_fp_seg((const uint8_t *)data - offset)
                             << 16 | offset;
#ifdef SAVEGAME_BREAK
        value = (int32_t)where / 2;
#else
        value = (int32_t)(0u - where) / 2;
#endif
    }
    script->instruction = (uint16_t *)(uintptr_t)(uint32_t)value;
    script->image = NULL;
}
#endif

/* Write a record that save_pc has prepared, its Script at `at`, in the
 * layout of the file; `bytes` is its DOS size. Returns bytes. */
static uint16_t put_record(uint8_t *out, const void *record, unsigned at,
                           unsigned bytes)
{
    const uint8_t *from = record;
    struct Script script;
    uint32_t instruction;
    unsigned i;

    memcpy(&script, from + at, sizeof script);
    instruction = (uint32_t)(uintptr_t)script.instruction;
    memcpy(out, from, at);
    for (i = 0; i < 4; i++) out[at + i] = (uint8_t)(instruction >> 8 * i);
    memset(out + at + 4, 0, 4);
    /* the rest of the Script and what follows it */
    memcpy(out + at + 8, from + at + sizeof script - sizeof script.rest,
           bytes - at - 8);
    return (uint16_t)bytes;
}

/* [330B:037E] UNIT: the unit records, the script position made a number. */
uint16_t save_units(uint8_t *output)
{
    uint16_t used = 0;
    struct Unit *current, copy;

    for (current = unit_first(NULL, -1, -1); current;
         current = unit_next(NULL)) {
        memcpy(&copy, current, sizeof copy);
        save_pc(&copy.script);
        used = (uint16_t)(used + put_record(output, &copy, 0x12, UNIT_BYTES));
        output += UNIT_BYTES;
    }
    return used;
}

/* [330B:0406] BLDG: the structure records, likewise. */
uint16_t save_structures(uint8_t *output)
{
    uint16_t used = 0;
    struct Structure *current, copy;

    for (current = structure_first(NULL, -1, -1); current;
         current = structure_next(NULL)) {
        memcpy(&copy, current, sizeof copy);
        save_pc(&copy.script);
        used = (uint16_t)(used +
                          put_record(output, &copy, 0x12, STRUCTURE_BYTES));
        output += STRUCTURE_BYTES;
    }
    return used;
}

/* [330B:048B] TEAM: the team records, likewise. */
uint16_t save_teams(uint8_t *output)
{
    uint16_t used = 0;
    struct Team *current, copy;

    for (current = team_first(NULL, -1); current; current = team_next(NULL)) {
        memcpy(&copy, current, sizeof copy);
        save_pc(&copy.script);
        used = (uint16_t)(used + put_record(output, &copy, 0x1e, TEAM_BYTES));
        output += TEAM_BYTES;
    }
    return used;
}
