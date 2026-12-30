/* What backdrop.c asks of the game (backdrop_game.c). */
#ifndef DOS_HOST_BACKDROP_GAME_H
#define DOS_HOST_BACKDROP_GAME_H

#include "backdrop.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int top;         /* the row of tiles at the upper edge of the field, 0 to 24 */
    int skip, limit; /* seconds of the battle: not shown, the longest */
} BackdropPlace;

extern const int backdrop_scenarios;
/* The text of a scenario file, made from the tables here; its length. Before
 * the program starts. */
int backdrop_scenario(int number, char *text, int room, BackdropPlace *place);
void backdrop_game_prepare(void);  /* before the program starts */
bool backdrop_game_playing(void);  /* called often; true in the main loop */
void backdrop_game_uncover(void);  /* no fog */
bool backdrop_game_over(void);     /* too few are left to fight */
/* Paint the field, BACKDROP_WIDTH by BACKDROP_HEIGHT; 768 colours of 6 bits. */
void backdrop_game_draw(int top, uint8_t *pixels, uint8_t *colors);

#endif
