/* The scenario writer: writes the running mission back into its
 * SCEN*.INI file, the counterpart of the loader in scenload.c.
 *
 * Segment 32F9 (overlay, directory row 205), 0000..085B, one original
 * source file; the names are assigned, not historical.
 *
 * Its one caller is campaign_save_scenario (mission.c), for which no
 * caller was found.
 *
 * Build: -ml -i64 -d.
 * EXACT: -d, "%d" is the end of the literal "GEN%d". */
#include <stdio.h>
#include <string.h>
#include "dune2.h"

/* EXACT: the public routines of this file in front of the declaration
 * headers: the order of first declaration is the order of the overlay
 * entries. */
void far scenario_save(int mission, int owner);

#include "g_data.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_tiles.h"
#include "g_saves.h"
#include "e_video.h"
#include "e_files.h"

#define put_text ini_write_string
#define put_number ini_write_number
#define SCEN scenario
#define HOUSE(n) house_info[n].name

/* Empty a section by writing a null value for every key found in it. The
 * list of the key names is put behind the text.
 * DEFECT: if the section is missing, ini_get writes no list and the loop
 * takes what the buffer held there.
 * DEFECT: the size does not leave out the two bytes in front of the list, so
 * ini_get puts a NUL into the second byte behind the buffer. */
#define ERASE(section)                                                        \
    key = ini + strlen(ini) + 2;                                              \
    ini_get(section, 0, 0, key, audio_voice_capacity - strlen(ini), ini);     \
    while (*key) {                                                            \
        put_text(section, key, 0, ini);                                       \
        key += strlen(key) + 1;                                               \
    }

/* Write the key label of [MAP]: the numbers of all tiles whose ground passes
 * the test, separated by commas.
 * DEFECT: the list has no bound check against text, 128 bytes; an empty
 * list is not written, so an old line stays. */
#define PLACES(label, test)                                                   \
    *text = 0;                                                                \
    i = 0;                                                                    \
    for (j = 0; j < MAP_TILES; j++) {                                         \
        Word ground;                                                          \
        ground = map_records[j].ground;                                       \
        if (test) {                                                           \
            if (i) {                                                          \
                strcat(text, ",");                                            \
                i++;                                                          \
            }                                                                 \
            sprintf(text + i, "%d", j);                                       \
            i = strlen(text);                                                 \
        }                                                                     \
    }                                                                         \
    if (i) put_text("MAP", label, text, ini)

/* [32F9:0000] Write the mission into SCEN<letter of the house><mission>.INI.
 * An existing file is read and changed in place; else a new one is begun
 * with a comment line. Nothing happens if owner is -1.
 *
 * Teams, reinforcements, starport stock, single tiles and MaxUnit are not
 * written.
 *
 * DEFECT: the buffer is not cleared and the file read has no NUL put
 * after it, so the text ends where the buffer had a zero before. */
void far scenario_save(int mission, int owner)
{
    Text ini;
    int file;
    char filename[14], text[128];
    register int i, j;

    if (owner == -1) return;
    ini = audio_voice_buffer;
    /* The loader (scenload.c) empties its text buffer here, so that the
     * text ends in a NUL. GUESS: slot 3 was the buffer once. */
    resource_slot_clear(SLOT_BACK);
    sprintf(filename, "SCEN%c%03d.INI", *HOUSE(owner), mission);
    if (file_find(filename))
        resource_read_file(filename, ini, audio_voice_capacity);
    else
        sprintf(ini, "; Scenario %d control for house %s.\r\n", mission,
                HOUSE(owner));
    /* The settings of the mission. */
    put_number("BASIC", "WinFlags", SCEN.win_flags, ini);
    put_number("BASIC", "LoseFlags", SCEN.lose_flags, ini);
    put_number("MAP", "Seed", SCEN.seed, ini);
    put_number("BASIC", "TacticalPos", view_origin, ini);
    put_number("BASIC", "CursorPos", selection_shown_tile, ini);
    put_number("BASIC", "MapScale", SCEN.map_scale, ini);
    put_number("BASIC", "TimeOut", SCEN.timeout, ini);
    put_text("BASIC", "BriefPicture", SCEN.brief_picture, ini);
    put_text("BASIC", "WinPicture", SCEN.win_picture, ini);
    put_text("BASIC", "LosePicture", SCEN.lose_picture, ini);

    /* The houses. */
    {
        House far *house;
        Text name;
        for (house = house_first(0); house; house = house_next(0)) {
            name = HOUSE(house->index);
            put_text(name, "Brain",
                     house->flags & HOUSE_FLAG_HUMAN ? "Human" : "CPU", ini);
            put_number(name, "Credits", house->credits, ini);
            put_number(name, "Quota", house->quota, ini);
        }
    }

    /* The units: ID<number>=house,type,strength,tile,facing,action */
    {
        Unit far *unit;
        char id[10];
        Text key;
        ERASE("UNITS");
        for (unit = unit_first(0, -1, -1); unit; unit = unit_next(0)) {
            /* As the loader does for the units it makes. */
            if (editor_mode) unit->flags |= UNIT_FLAG_NOT_BUILT;
            sprintf(id, "ID%03d", unit->index);
            sprintf(text, "%s,%s,%d,%u,%d,%s", HOUSE(unit->owner),
                    unit_types[unit->type].name,
                    Cardinal_To_Fixed(unit_types[unit->type].hitpoints,
                                      unit->hitpoints),
                    position_tile(unit->position), unit->facing[0].current,
                    action_types[unit->action].name);
            put_text("UNITS", id, text, ini);
        }
    }

    /* The structures: ID<number>=house,type,strength,tile */
    {
        char id[10];
        Structure far *building;
        Text key;
        ERASE("STRUCTURES");
        for (building = structure_first(0, -1, -1); building;
             building = structure_next(0)) {
            sprintf(id, "ID%03d", building->index);
            sprintf(
                text, "%s,%s,%d,%u", HOUSE(building->owner),
                structure_types[building->type].name,
                Cardinal_To_Fixed(structure_types[building->type].hitpoints,
                                  building->hitpoints),
                position_tile(building->position));
            put_text("STRUCTURES", id, text, ini);
        }
        /* Slabs and walls are tiles only: one GEN<tile> line for each. */
        for (i = 0; i < MAP_TILES; i++) {
            j = Terrain_Type(i);
            if (j != LANDSCAPE_SLAB && j != LANDSCAPE_WALL) continue;
            sprintf(id, "GEN%d", i);
            sprintf(text, "%s,%s", HOUSE(map_records[i].flags & TILE_HOUSE),
                    structure_types[j == LANDSCAPE_SLAB ? STRUCTURE_SLAB
                                                        : STRUCTURE_WALL]
                        .name);
            put_text("STRUCTURES", id, text, ini);
        }
    }

    /* The places of blooms and spice fields on the map. */
    PLACES("Bloom", ground == bloom_image);
    PLACES("Field", ground == GROUND_EDITOR_FIELD);
    PLACES("Special", bloom_image + 1 == ground);

    file = file_open(filename, FILE_WRITE);
    file_write(file, ini, strlen(ini));
    file_close(file);
}
