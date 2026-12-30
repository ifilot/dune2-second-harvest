// The file formats of the game, for Enhanced (enhanced/art.c).
// tools/dune2_asset_export.py describes them. A file that is not as it should
// be ends the loading through need().
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *data;
    size_t size;
} Span;

_Noreturn void decode_failed(const char *what); // of the user of this file
void *decode_room(size_t size);                 // likewise: zeroed, until the end of the loading
static inline void need(bool good, const char *what) {
    if (!good)
        decode_failed(what);
}

unsigned word_at(Span b, size_t at);     // little-endian
uint32_t long_at(Span b, size_t at);     // little-endian
uint32_t big_long_at(Span b, size_t at); // big-endian, as in FORM files
Span part(Span b, size_t at, size_t size);

Span pak_member(Span pak, const char *name); // {0} when it is not there
Span iff_chunk(Span form, const char type[4], const char tag[4]);

size_t lcw_decode(Span from, uint8_t *to, size_t room); // gives the bytes made
void cps_decode(Span file, uint8_t pixels[64000]);
Span cps_palette(Span file);

typedef struct {
    int width, height, flags;
    uint8_t *pixels; // NULL: no such picture
} Shape;
Shape *shp_decode(Span file, int *count);

typedef struct {
    int frames, width, height, delta_room;
} Movie;
Movie wsa_head(Span file);
// All frames behind each other. seed is the picture before the first one, or
// NULL for black.
void wsa_decode(Span file, const uint8_t *seed, uint8_t *to, int frames);

uint8_t *icn_decode(Span file, int *count); // of 16 by 16
// Group number of ICON.MAP; gives the count.
int icon_group(Span file, int number, int *tiles, int room);

typedef struct {
    int height;
    Shape glyphs[256];
} Font;
void fnt_decode(Span file, Font *font);

typedef struct {
    uint8_t *samples;
    size_t size;
    int rate;
} Sound;
Sound voc_decode(Span file);

// Strings of a text table, number k, unpacked.
int text_count(Span table);
char *text_unpack(Span packed); // until the first zero
char *text_line(Span table, int k);

typedef struct {
    const char *section, *key, *value;
} Entry;
typedef struct {
    Entry *entries;
    int count;
} Ini;
// With only_entries, lines without = are nothing, as for the reader of DOS.
Ini ini_read(Span text, bool only_entries);
bool ini_has(const Ini *ini, const char *section);
const char *ini_value(const Ini *ini, const char *section, const char *key);
