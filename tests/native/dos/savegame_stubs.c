/* The pools and counting routines that the replaced loaders and writers use,
 * for savegame_check.py. Lists are in pool order over the used records. */
#include <stdint.h>
#include <string.h>

#define UNITS 102
#define STRUCTURES 82
#define TEAMS 16
#define UNIT_HOST 136
#define STRUCTURE_HOST 96
#define TEAM_HOST 91

uint8_t unit_records[UNITS][UNIT_HOST];
uint8_t structure_records[STRUCTURES][STRUCTURE_HOST];
uint8_t team_records[TEAMS][TEAM_HOST];
struct ScriptImage { uint16_t *text, *data; uint8_t rest[18]; }
    unit_script, build_script, team_script;
uint8_t can_upgrade[STRUCTURES];
int recounts[3];
static int unit_at, structure_at, team_at;

static uint8_t *next(uint8_t *pool, int count, int size, int flag, int *at)
{
    while (*at < count) {
        uint8_t *r = pool + size * (*at)++;
        if (r[flag] & 1) return r;
    }
    return 0;
}

void *unit_next(void *s) { (void)s; return next(unit_records[0], UNITS, UNIT_HOST, 4, &unit_at); }
void *unit_first(void *s, int16_t h, int16_t t) { (void)h; (void)t; unit_at = 0; return unit_next(s); }
void *structure_next(void *s) { (void)s; return next(structure_records[0], STRUCTURES, STRUCTURE_HOST, 4, &structure_at); }
void *structure_first(void *s, int16_t o, int16_t t) { (void)o; (void)t; structure_at = 0; return structure_next(s); }
void *team_next(void *s) { (void)s; return next(team_records[0], TEAMS, TEAM_HOST, 2, &team_at); }
void *team_first(void *s, int16_t o) { (void)o; team_at = 0; return team_next(s); }

/* null outside the pool, as v1.07 and v1.0 */
void *unit_get(int16_t i) { return i >= 0 && i < UNITS ? unit_records[i] : 0; }
void *structure_by_index(int16_t i) { return i >= 0 && i < STRUCTURES ? structure_records[i] : 0; }
void *team_get(int16_t i) { return i >= 0 && i < TEAMS ? team_records[i] : 0; }
int16_t structure_can_upgrade(void *p)
{
    return can_upgrade[((uint8_t *)p - structure_records[0]) / STRUCTURE_HOST];
}
void unit_recount(void) { recounts[0]++; }
void structure_recount(void) { recounts[1]++; }
void team_recount(void) { recounts[2]++; }
