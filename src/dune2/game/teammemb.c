/* Which team a unit belongs to: a unit joins a team or leaves it.
 *
 * Resident segment 1458 (directory row 30), 0005..009C. One original
 * source file without data of its own; the names are assigned, not
 * historical. Unit.team holds the index of the team plus 1, and 0 for
 * no team; Team.members counts the units.
 *
 * Build: bcc -ml -y. */
#include "dune2.h"
#include "g_houses.h"

/* [1458:0005] Add a unit to a team.
 *
 *   returns  how many more units the team can take; 0 also when the
 *            team or the unit is missing
 *
 * ORIGINAL: a unit that is in a team already is not taken out of it
 * first; the caller has to call team_leave. */
int far team_join(Team far *team, Unit far *unit)
{
    if (!team || !unit) return 0;
    unit->team = team->index + 1;
    team->members++;
    return team->maximum - team->members;
}

/* [1458:0048] Take a unit out of its team.
 *
 *   returns  how many more units that team can take; 0 also when the
 *            unit has no team */
int far team_leave(Unit far *unit)
{
    Team far *team;
    if (unit && unit->team) {
        team = team_get(unit->team - 1);
        team->members--;
        unit->team = 0;
        return team->maximum - team->members;
    }
    return 0;
}
