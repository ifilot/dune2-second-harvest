// The pictures of the game that Enhanced shows. They come from the files of the
// player (app/store.h), of version 1.07 but for two buildings, and nothing of them is in the program.
#pragma once
#include "app/store.h"
#include "assets/decode.h"
#include "rules.h"

// The numbers of the sprites are those of v1.07: its files behind each other.
enum { SPRITES = 355, LANDSCAPES = 81, TILE_DOTS = 16, WALLS = 12, FRAMES_MOST = 16, CRATERS = 6, BODIES = 6, WRECKS = 6, FOGS = 16,
       RADAR_SIDE = 64 };

typedef struct {
    uint8_t colors[256][3];                              // red, green, blue
    uint8_t dark[256]; // the colour of each in a shadow
    uint8_t grey[256]; // and where nobody watches
    uint8_t (*tiles)[TILE_DOTS * TILE_DOTS];
    int ground[LANDSCAPES]; // of the tiles, by Tile.image
    int slab, bloom, wall[WALLS], ruin; // ruin: of a wall
    int crater[2][CRATERS], body[BODIES]; // on sand and on rock; see blasts.c
    int fallen[WRECKS]; // aircraft, there too
    int fog[FOGS];      // by the sides where the next tile is covered: 1 north, 2 east, 4 south, 8 west
    // Its tiles, those of a frame behind each other. The first two frames are
    // the ruin and the building site.
    int building[BUILDING_TYPES][FRAMES_MOST * 9];
    int frames[BUILDING_TYPES];
    uint8_t *radar; // the small map goes off: pictures of RADAR_SIDE by RADAR_SIDE
    int radar_frames;
    Shape sprites[SPRITES];                              // 0 in a picture is nothing
    bool of_house[SPRITES];                              // has colors that a house changes
} Art;

// For who reads files of the game (sounds.c too): runs read, which ends early when
// one is not as it should be (assets/decode.h). Then it is false, and reason says why.
bool game_read(void (*read)(void *), void *to, char reason[STORE_REASON]);
Span game_file(const char *name); // {0} when there is none

// False when the files cannot be read; then reason says why.
bool art_load(Art *art, char reason[STORE_REASON]);
