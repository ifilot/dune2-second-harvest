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

static Span file_in(FileSet set, const char *name) {
    int count;
    const StoreFile *files = store_files(set, &count);
    for (int i = 0; files && i < count; i++) {
        if (!strstr(files[i].name, ".PAK"))
            continue;
        Span found = pak_member((Span){files[i].data, files[i].size}, name);
        if (found.data)
            return found;
    }
    return (Span){0};
}

Span game_file(const char *name) {
    int count;
    need(store_files(FILES_V107, &count) != NULL, store_missing(FILES_V107));
    return file_in(FILES_V107, name);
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

// A third of the way to black (remap_generate in Classic): never the colour itself.
static void darken(Art *art) {
    enum { BLACK = 12, PART = 84, LEVELS = 4 }; // of 256; the colours of the files have 64 levels
    static const uint8_t moving[] = {223, 239, 255}; // these change all the time
    for (int i = 1; i < 256; i++) {
        int least = INT32_MAX;
        for (int k = 1; k < 256; k++) {
            int off = 0;
            for (int part = 0; part < 3; part++) {
                const int from = art->colors[i][part] / LEVELS, to = art->colors[BLACK][part] / LEVELS;
                const int way = art->colors[k][part] / LEVELS - (from - ((from - to) * PART >> 8));
                off += way * way;
            }
            if (off < least && (k != i || i == BLACK))
                art->dark[i] = (uint8_t)k, least = off;
        }
    }
    for (size_t i = 0; i < sizeof moving; i++)
        art->dark[moving[i]] = moving[i];
}

// Half as bright, and with little left of its colour.
static void turn_grey(Art *art) {
    for (int i = 1; i < 256; i++) {
        const uint8_t *c = art->colors[i];
        const int light = (3 * c[0] + 6 * c[1] + c[2]) / 10;
        int least = INT32_MAX;
        for (int k = 1; k < 256; k++) {
            int off = 0;
            for (int part = 0; part < 3; part++) {
                const int way = art->colors[k][part] - (3 * light + c[part]) / 8;
                off += way * way;
            }
            if (off < least)
                art->grey[i] = (uint8_t)k, least = off;
        }
    }
}

// The dome of the hi-tech factory and the gate of the repair facility open step by step in
// v1.0. In the files of v1.07 those pictures are gone, though its program still shows
// their frames. So they come from v1.0, behind the other tiles.
static void art_opening(Art *art, int tiles) {
    static const struct { BuildingType type; uint8_t group; } opening[] = {{BUILDING_HI_TECH, 14}, {BUILDING_REPAIR, 22}};
    const Span map = file_in(FILES_V100, "ICON.MAP"), icons = file_in(FILES_V100, "ICON.ICN");
    if (!map.data || !icons.data)
        return; // it does without them
    int more, many[256];
    uint8_t (*from)[TILE_DOTS * TILE_DOTS] = (void *)icn_decode(icons, &more), (*all)[TILE_DOTS * TILE_DOTS];
    all = decode_room((size_t)(tiles + more) * sizeof *all);
    memcpy(all, art->tiles, (size_t)tiles * sizeof *all);
    memcpy(all + tiles, from, (size_t)more * sizeof *all);
    art->tiles = all;
    for (int k = 0; k < 2; k++) {
        const BuildingType type = opening[k].type;
        const int count = art->frames[type] * building_rules[type].width * building_rules[type].height;
        need(icon_group(map, opening[k].group, many, 256) == count, "a building has another size");
        for (int i = 0; i < count; i++) {
            need(many[i] < more, "a tile is missing");
            art->building[type][i] = tiles + many[i];
        }
    }
}

static void art_read(void *to) {
    Art *art = to;
    static const char *const sheets[] = {"MOUSE.SHP",  "BTTN.ENG",   "SHAPES.SHP",
                                         "UNITS2.SHP", "UNITS1.SHP", "UNITS.SHP"};
    Span colors = member("IBM.PAL");
    need(colors.size == 768, "the colors have another size");
    for (int i = 0; i < 768; i++) // of 64 levels
        art->colors[i / 3][i % 3] = (uint8_t)((colors.data[i] & 63) << 2 | (colors.data[i] & 63) >> 4);
    darken(art);
    turn_grey(art);
    // The groups of ICON.MAP, from the table of the original (strudata.c).
    static const uint8_t groups[BUILDING_TYPES] = {8,  8,  11, 12, 13, 14, 15, 16, 17, 19,
                                                   18, 20, 21, 22, 6,  23, 24, 25, 26};
    enum { ROCK_GROUP = 1, SAND_GROUP = 2, FALLEN_GROUP = 3, BODY_GROUP = 4, WALL_GROUP = 6, FOG_GROUP = 7, SLAB_GROUP = 8, LAND_GROUP = 9, BLOOM_GROUP = 10 };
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
    need(icon_group(map, FALLEN_GROUP, many, 256) >= WRECKS, "the wrecks have another size");
    memcpy(art->fallen, many, sizeof art->fallen);
    need(icon_group(map, FOG_GROUP, many, 256) >= FOGS, "the fog has another size");
    for (int i = 0; i < FOGS; i++)
        need((art->fog[i] = many[i]) < tiles, "a tile is missing");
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
    art_opening(art, tiles);
    const Span noise = member("STATIC.WSA");
    const Movie movie = wsa_head(noise);
    need(movie.width == RADAR_SIDE && movie.height == RADAR_SIDE, "the radar has another size");
    art->radar = decode_room((size_t)movie.frames * RADAR_SIDE * RADAR_SIDE);
    art->radar_frames = movie.frames;
    wsa_decode(noise, NULL, art->radar, movie.frames);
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
