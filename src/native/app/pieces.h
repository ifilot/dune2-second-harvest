// What the menus are made of, that of the launcher (look.c) and that of a match
// (enhanced/pause.c): plaques of gold and panels of stone in a column on the
// left, below the title, and a dark bar at the bottom with the keys. The letters
// are the launcher's own, because it writes before it has the game's files; only
// the title is the game's.
#pragma once
#include "ui/surface.h"
#include <stddef.h>

typedef struct {
    int fill, light, dark, ink;
} Style;
enum {
    CLEAR, // 0: what is behind
    EDGE,
    SHADE,
    BAR,
    BAR_TEXT,
    TEXT,
    TEXT_SHADE,
    FAINT,
    HARVEST,
    HARVEST_SHADE,
    RING,
    FIELD,
    FIELD_EDGE,
    GOLD,
    BRIGHT = GOLD + 4,
    DIM = BRIGHT + 4,
    STONE = DIM + 4,
    OWN_TITLE = STONE + 4,
    HOUSE_COLORS, // Harkonnen, Atreides, Ordos
    LAND_COLORS = HOUSE_COLORS + 3, // by Land (maps.h)
    WHITE_MARK = LAND_COLORS + 6,
    TITLE // and what follows: the colours of the game's title
};
#define STYLE(first) ((Style){(first), (first) + 1, (first) + 2, (first) + 3})
void piece_colors(uint8_t *colors); // red, green, blue and how much it covers, for all but the title

// The column: from LEFT to RIGHT, IN and OUT of its panels. Under the title.
enum { TOP = 81, LEFT = 20, RIGHT = 327, IN = 36, OUT = 311 };
enum { HALF = 133, SECOND = 178 }; // two buttons beside each other in a panel
// Rows of three or four, each below its name.
enum { NAMED = TOP + 39, NAMED_ROW = 33, THIRD = 89, FOURTH = 65 };
// The saved matches: a wider panel.
enum { ROWS = TOP + 26, ROW_WIDTH = 440 };

int piece_wide(int size, int gap, const char *label);
void piece_letters(Surface s, int x, int y, int size, int gap, int color, const char *label);
void piece_words(Surface s, int x, int y, int color, const char *label);
void piece_centred(Surface s, int x, int y, int color, const char *label);
void piece_part(Surface s, int x, int y, const char *label); // the name of a part of a panel
void piece_plaque(Surface s, Rect b, Style style, bool pressed);
void piece_panel(Surface s, Rect b, const char *heading);
// Broken between words; gives the row below it.
int piece_paragraph(Surface s, int x, int y, int columns, int color, const char *label);
// The end of a name that is too long for its place, as dots and what fits.
void piece_folder(char *out, size_t room, int columns, const char *folder);

// ROW: a line of stone, as of a saved match. CHOICE: one of a row, of which one is held.
// LINE: the same in a list on a dark ground.
typedef enum { PIECE_BUTTON, PIECE_ROW, PIECE_CHOICE, PIECE_LINE } PieceKind;
enum { ITEM_HERE = 1, ITEM_READY = 2, ITEM_HELD = 4 };
void piece_item(Surface s, Rect b, PieceKind kind, unsigned state, const char *name, int size);
// where and path on the left, the keys on the right; or what there is to say.
void piece_bar(Surface s, const char *message, const char *where, const char *path, const char *keys);
void piece_title(Surface s, uint8_t *colors); // and its colours
