/* The keywords of the scenario files: four lookups that turn a word of
 * a scenario into the number the game uses. This file also holds the
 * shared game variables and tables, which it includes.
 *
 * Segment 1137 (directory row 23), [1137:0008] to [1137:010D], one
 * original source file; the names are assigned, not historical.
 *
 * Main data: the tables of globals.c that are searched here:
 * action_types, house_info, movement_names and team_action_names.
 *
 * The four are called while a scenario is loaded (scenload.c). Each
 * compares without regard to case and returns the number of the first
 * match, or -1.
 *
 * Build: -ml -d.
 * EXACT: globbss.c, the variables without a value, stands in front of the
 * declaration headers (dune2.h); the order of the definitions in it and in
 * the other two files is the layout of their data. */
#include <string.h>
#include "dune2.h"

#include "globbss.c"

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_widget.h"
#include "g_menus.h"

#include "widgdata.c"
#include "globals.c"

/* [1137:0008] The unit action with this name, ACTION_..., or -1 also for
 * a null name. */
int far scenario_action(Text name)
{
    register int i;
    if (name)
        for (i = 0; i < ACTION_TYPES; i++)
            if (!stricmp(action_types[i].name, name)) return i;
    return -1;
}

/* [1137:0054] The house with this name, HOUSE_..., or -1 also for a null
 * name. */
int far scenario_house(Text name)
{
    register int i;
    if (name)
        for (i = 0; i < HOUSE_TYPES; i++)
            if (!stricmp(house_info[i].name, name)) return i;
    return -1;
}

/* [1137:0099] The movement class with this name, MOVEMENT_..., or -1.
 *
 * ORIGINAL: unlike the two above, no test for a null name. */
int far scenario_movement(Text name)
{
    register int i;
    for (i = 0; i < MOVEMENT_TYPES; i++)
        if (!stricmp(movement_names[i], name)) return i;
    return -1;
}

/* [1137:00D3] The team action with this name, the number of
 * Team.action, or -1.
 *
 * ORIGINAL: no test for a null name. */
int far scenario_team_action(Text name)
{
    register int i;
    for (i = 0; i < TEAM_ACTIONS; i++)
        if (!stricmp(team_action_names[i], name)) return i;
    return -1;
}
