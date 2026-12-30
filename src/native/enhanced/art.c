#include "art.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static jmp_buf failed;
static const char *problem;

_Noreturn void decode_failed(const char *what) {
    problem = what;
    longjmp(failed, 1);
}

// Pictures and sounds stay until the end of the program.
void *decode_room(size_t size) {
    void *room = calloc(1, size ? size : 1);
    need(room != NULL, "there is not enough memory");
    return room;
}

Span game_file(const char *name) {
    int count;
    const StoreFile *files = store_files(FILES_V107, &count);
    need(files != NULL, store_missing(FILES_V107));
    for (int i = 0; i < count; i++) {
        if (!strstr(files[i].name, ".PAK"))
            continue;
        Span found = pak_member((Span){files[i].data, files[i].size}, name);
        if (found.data)
            return found;
    }
    return (Span){0};
}

static Span member(const char *name) {
    const Span found = game_file(name);
    need(found.data != NULL, name);
    return found;
}

bool game_read(void (*read)(void *), void *to, char reason[STORE_REASON]) {
    if (setjmp(failed)) {
        snprintf(reason, STORE_REASON, "The files cannot be read: %s.", problem);
        return false;
    }
    read(to);
    return true;
}

static void art_read(void *to) {
    Art *art = to;
    static const char *const sheets[] = {"MOUSE.SHP",  "BTTN.ENG",   "SHAPES.SHP",
                                         "UNITS2.SHP", "UNITS1.SHP", "UNITS.SHP"};
    Span colors = member("IBM.PAL");
    need(colors.size == 768, "the colors have another size");
    for (int i = 0; i < 768; i++) // of 64 levels
        art->colors[i / 3][i % 3] = (uint8_t)((colors.data[i] & 63) << 2 | (colors.data[i] & 63) >> 4);
    // The groups of ICON.MAP, from the table of the original (strudata.c).
    static const uint8_t groups[BUILDING_TYPES] = {8,  8,  11, 12, 13, 14, 15, 16, 17, 19,
                                                   18, 20, 21, 22, 6,  23, 24, 25, 26};
    enum { ROCK_GROUP = 1, SAND_GROUP = 2, BODY_GROUP = 4, WALL_GROUP = 6, SLAB_GROUP = 8, LAND_GROUP = 9, BLOOM_GROUP = 10 };
    const Span map = member("ICON.MAP");
    int tiles, many[256];
    art->tiles = (void *)icn_decode(member("ICON.ICN"), &tiles);
    need(icon_group(map, LAND_GROUP, art->ground, LANDSCAPES) == LANDSCAPES,
         "the landscape has another size");
    need(icon_group(map, WALL_GROUP, many, 256) > WALLS, "the walls have another size");
    memcpy(art->wall, many + 1, sizeof art->wall);
    art->ruin = many[0];
    need(icon_group(map, SAND_GROUP, many, 256) >= CRATERS, "the craters have another size");
    memcpy(art->crater[0], many, sizeof *art->crater);
    need(icon_group(map, ROCK_GROUP, many, 256) >= CRATERS, "the craters have another size");
    memcpy(art->crater[1], many, sizeof *art->crater);
    need(icon_group(map, BODY_GROUP, many, 256) >= BODIES, "the bodies have another size");
    memcpy(art->body, many, sizeof art->body);
    need(icon_group(map, SLAB_GROUP, many, 256) > 2, "the slab has another size");
    art->slab = many[2];
    need(icon_group(map, BLOOM_GROUP, many, 256) > 0 && many[0] < tiles, "the spice bloom is missing");
    art->bloom = many[0];
    for (int i = 0; i < LANDSCAPES; i++)
        need(art->ground[i] < tiles, "a tile is missing");
    for (int type = 0; type < BUILDING_TYPES; type++) {
        if (groups[type] == WALL_GROUP || groups[type] == SLAB_GROUP)
            continue;
        const int each = building_rules[type].width * building_rules[type].height;
        const int count = icon_group(map, groups[type], many, 256);
        art->frames[type] = count / each < FRAMES_MOST ? count / each : FRAMES_MOST;
        need(art->frames[type] > 2, "a building has another size");
        for (int i = 0; i < art->frames[type] * each; i++) {
            need(many[i] < tiles, "a tile is missing");
            art->building[type][i] = many[i];
        }
    }
    int all = 0;
    for (size_t i = 0; i < sizeof sheets / sizeof *sheets; i++) {
        int count;
        Shape *shapes = shp_decode(member(sheets[i]), &count);
        need(all + count <= SPRITES, "there are too many sprites");
        for (int k = 0; k < count; k++, all++) {
            art->sprites[all] = shapes[k];
            art->of_house[all] = shapes[k].flags & 1;
        }
        free(shapes);
    }
    need(all == SPRITES, "there are too few sprites");
}

bool art_load(Art *art, char reason[STORE_REASON]) { return game_read(art_read, art, reason); }
