/* Replacements of the functions of src/dune2/game/loadgame.c that read
 * records with pointers. The other functions of loadgame.c (load_info,
 * load_map, load_houses, load_word, load_long, load_byte, load_block) are
 * translated by the tool and are not here: their records have no pointers.
 *
 * Replaced (stub segment 32C3): [32C3:03A5] load_units, [32C3:041D]
 * load_structures, [32C3:04B2] load_teams, [32C3:0603] load_pc.
 *
 * The records of the file are 8 bytes smaller than the host's (savegame.c).
 *
 * DUNE2_V107 builds the v1.07 routines: a record whose number is outside
 * its pool is skipped, a loaded unit counts as seen by its own house, and a
 * null instruction stays null.
 *
 * LOADGAME_BREAK is for tests/native/dos/savegame_check.py. */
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

/* The host place of a byte of a record from the DOS offset behind the
 * pointers of a Script. */
#define BEHIND(dos) ((dos) - 8 + 2 * sizeof(void *))

extern struct ScriptImage unit_script, build_script, team_script;
extern struct Unit *unit_get(int16_t index);
extern struct Structure *structure_by_index(int16_t index);
extern struct Team *team_get(int16_t index);
extern int16_t structure_can_upgrade(struct Structure *building);
extern void unit_recount(void);
extern void structure_recount(void);
extern void team_recount(void);

/* [32C3:0603] Make the script of a loaded record point into the program
 * script again: the low word of the saved instruction is a word number in
 * its data. The offset wraps within the segment of data, as in DOS.
 *
 * DEFECT: the null pointer of a stopped script does not come back as null
 * (save_pc in savegame.c). */
void load_pc(struct Script *state, struct ScriptImage *script)
{
    uint16_t word = (uint16_t)(uintptr_t)state->instruction;
    uint16_t offset, moved;

    state->image = script;
#ifdef DUNE2_V107
    if (!state->instruction) return; /* all four bytes of the file are 0 */
#endif
    if (!script->data) {            /* no program: DOS points anywhere */
        state->instruction = NULL;
        return;
    }
    offset = script_data_offset(script);
#ifdef LOADGAME_BREAK
    state->instruction = script->data + word;
    (void)offset;
    (void)moved;
#else
    moved = (uint16_t)(offset + 2u * word);
    state->instruction =
        (uint16_t *)((uint8_t *)script->data + ((int32_t)moved - offset));
#endif
}

/* Read a record of the file, its Script at `at`, `bytes` long, into the
 * host layout. */
static void get_record(void *record, const uint8_t *in, unsigned at,
                       unsigned bytes)
{
    uint8_t *to = record;
    struct Script script;
    uint32_t instruction;

    instruction = (uint32_t)in[at] | (uint32_t)in[at + 1] << 8 |
                  (uint32_t)in[at + 2] << 16 | (uint32_t)in[at + 3] << 24;
    script.instruction = (uint16_t *)(uintptr_t)instruction;
    script.image = NULL;
    memcpy(script.rest, in + at + 8, sizeof script.rest);
    memcpy(to, in, at);
    memcpy(to + at, &script, sizeof script);
    memcpy(to + at + sizeof script, in + at + 53, bytes - at - 53);
}

static int16_t word_at(const uint8_t *p)
{
    return (int16_t)(uint16_t)(p[0] | p[1] << 8);
}

/* [32C3:03A5] UNIT: the unit records, each into the pool slot it had. The
 * script position is turned into a pointer and both countdowns are
 * cleared. */
void load_units(uint8_t *input, uint16_t left)
{
    struct Unit copy;
    uint8_t *bytes = (uint8_t *)&copy;

    while (left) {
        get_record(&copy, input, 0x12, UNIT_BYTES);
        input += UNIT_BYTES;
        left = (uint16_t)(left - UNIT_BYTES);
        load_pc(&copy.script, &unit_script);
        memset(bytes + 0x10, 0, 2);             /* delay */
        memset(bytes + BEHIND(0x70), 0, 2);     /* frame_delay */
#ifdef DUNE2_V107
        {
            uint8_t *item = (uint8_t *)unit_get(word_at(bytes));
            if (item) {
                memcpy(item, &copy, sizeof copy);
                /* seen |= 1 << owner; the shift counts 5 bits of CL */
                item[9] |= (uint8_t)(1u << (item[8] & 31));
            }
        }
#else
        memcpy(unit_get(word_at(bytes)), &copy, sizeof copy);
#endif
    }
    unit_recount();
}

/* [32C3:041D] BLDG: the structure records. An upgrade_left of 0 is set to
 * 100 again if the structure can be upgraded. */
void load_structures(uint8_t *input, uint16_t left)
{
    struct Structure copy, *item;
    uint8_t *upgrade_left;

    while (left) {
        get_record(&copy, input, 0x12, STRUCTURE_BYTES);
        input += STRUCTURE_BYTES;
        left = (uint16_t)(left - STRUCTURE_BYTES);
        load_pc(&copy.script, &build_script);
        item = structure_by_index(word_at(copy.head));
#ifdef DUNE2_V107
        if (!item) continue;
#endif
        memcpy(item, &copy, sizeof copy);
        upgrade_left = (uint8_t *)item + BEHIND(0x4f);
        if (*upgrade_left == 0)
            *upgrade_left = structure_can_upgrade(item) ? 100 : 0;
    }
    structure_recount();
}

/* [32C3:04B2] TEAM: the team records. */
void load_teams(uint8_t *input, uint16_t left)
{
    struct Team copy;

    while (left) {
        get_record(&copy, input, 0x1e, TEAM_BYTES);
        input += TEAM_BYTES;
        left = (uint16_t)(left - TEAM_BYTES);
        load_pc(&copy.script, &team_script);
#ifdef DUNE2_V107
        {
            struct Team *item = team_get(word_at(copy.head));
            if (item) memcpy(item, &copy, sizeof copy);
        }
#else
        memcpy(team_get(word_at(copy.head)), &copy, sizeof copy);
#endif
    }
    team_recount();
}
