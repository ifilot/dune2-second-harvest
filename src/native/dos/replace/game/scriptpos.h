/* The offset that DOS has in the far pointer to the data of a program
 * script. The host's dos_fp_off is the normalized one, below 16.
 *
 * A script that owns its memory has each part in a block of its own, at
 * offset 0 (build_script, team_script). The other one, unit_script, lies in
 * the storage that initialize_icons gives it: 256 bytes after the normalized
 * facing_table, its text first, then its order table, then the data, and the
 * pointer is advanced without being normalized (script.c,
 * script_resource_load). */
#ifndef DUNE2_PORT_SCRIPTPOS_H
#define DUNE2_PORT_SCRIPTPOS_H

#include <stdint.h>
#include "../../engine/memory/farptr.h"

#define SCRIPT_STORAGE_AT 0x100 /* from facing_table to the storage */

#pragma pack(push, 1)
struct ScriptImage {                /* script.h, as the translator lays it out */
    uint16_t *text, *data, *order;
    uint16_t order_word_count, data_word_count;
    void *callbacks;
    uint16_t owns_storage;
};
#pragma pack(pop)

static inline uint16_t script_data_offset(const struct ScriptImage *script)
{
    const uint16_t *start = script->text ? script->text : script->order;

#ifdef SCRIPTPOS_BREAK
    return dos_fp_off(script->data); /* for tests: the normalized offset */
#endif
    if (script->owns_storage || !start) return dos_fp_off(script->data);
    return (uint16_t)(SCRIPT_STORAGE_AT + dos_fp_off(start) +
                      2 * (script->data - start));
}

#endif
