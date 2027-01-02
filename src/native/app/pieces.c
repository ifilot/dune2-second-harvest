#include "pieces.h"
#include "settings.h"
#include "title.h"
#include <stdio.h>
#include <string.h>

static const uint8_t own[4 * TITLE] = {
#define RGB(color, r, g, b) [4 * (color)] = r, g, b, 255
    RGB(EDGE, 16, 10, 4),
    [4 * SHADE] = 0,
    0,
    0,
    190,
    [4 * BAR] = 14,
    10,
    6,
    225,
    RGB(BAR_TEXT, 232, 214, 170),
    RGB(TEXT, 236, 220, 180),
    RGB(TEXT_SHADE, 20, 14, 8),
    RGB(FAINT, 176, 158, 128),
    RGB(HARVEST, 238, 196, 96),
    RGB(HARVEST_SHADE, 40, 20, 0),
    RGB(RING, 255, 240, 170),
    RGB(FIELD, 58, 48, 36),
    RGB(FIELD_EDGE, 124, 108, 84),
    RGB(GOLD, 176, 125, 34),
    RGB(GOLD + 1, 232, 190, 96),
    RGB(GOLD + 2, 96, 60, 12),
    RGB(GOLD + 3, 48, 26, 4),
    RGB(BRIGHT, 214, 164, 60),
    RGB(BRIGHT + 1, 255, 232, 150),
    RGB(BRIGHT + 2, 120, 76, 14),
    RGB(BRIGHT + 3, 150, 16, 8),
    RGB(DIM, 120, 96, 52),
    RGB(DIM + 1, 160, 136, 84),
    RGB(DIM + 2, 70, 48, 16),
    RGB(DIM + 3, 78, 56, 22),
    RGB(STONE, 92, 78, 60),
    RGB(STONE + 1, 140, 122, 96),
    RGB(STONE + 2, 40, 32, 24),
    RGB(STONE + 3, 220, 200, 160),
    RGB(OWN_TITLE, 190, 24, 16),
    RGB(HOUSE_COLORS, 214, 40, 28),
    RGB(HOUSE_COLORS + 1, 72, 116, 232),
    RGB(HOUSE_COLORS + 2, 64, 190, 64),
    RGB(LAND_COLORS, 214, 146, 74),
    RGB(LAND_COLORS + 1, 192, 124, 58),
    RGB(LAND_COLORS + 2, 104, 96, 78),
    RGB(LAND_COLORS + 3, 64, 56, 46),
    RGB(LAND_COLORS + 4, 204, 92, 34),
    RGB(LAND_COLORS + 5, 160, 56, 16),
    RGB(WHITE_MARK, 255, 255, 255),
#undef RGB
};

void piece_colors(uint8_t *colors) { memcpy(colors, own, sizeof own); }

// Letters of any size and with a gap between them, for names and headings.
int piece_wide(int size, int gap, const char *label) {
    return (int)strlen(label) * (6 * size + gap) - size - gap;
}

void piece_letters(Surface s, int x, int y, int size, int gap, int color, const char *label) {
    for (; *label; label++, x += 6 * size + gap)
        for (int i = 0; i < 5 * SMALL_ROWS; i++)
            if (small_dot(*label, i % 5, i / 5))
                box(s, (Rect){x + i % 5 * size, y + i / 5 * size, size, size}, color);
}

void piece_words(Surface s, int x, int y, int color, const char *label) {
    small_text(s, x, y, s.width / 6, color, label);
}

void piece_centred(Surface s, int x, int y, int color, const char *label) {
    piece_words(s, x - (small_columns(label) * 6 - 1) / 2, y, color, label);
}

// The name of a part of a panel.
void piece_part(Surface s, int x, int y, const char *label) {
    piece_letters(s, x + 1, y + 1, 1, 1, TEXT_SHADE, label);
    piece_letters(s, x, y, 1, 1, HARVEST, label);
}

// With a bevel two dots wide.
void piece_plaque(Surface s, Rect b, Style style, bool pressed) {
    box(s, (Rect){b.x - 1, b.y - 1, b.w + 2, b.h + 2}, EDGE);
    box(s, b, style.fill);
    for (int i = 0; i < 2; i++)
        frame(s, (Rect){b.x + i, b.y + i, b.w - 2 * i, b.h - 2 * i},
              pressed ? style.dark : style.light, pressed ? style.light : style.dark);
}

void piece_item(Surface s, Rect b, PieceKind kind, unsigned state, const char *name, int size) {
    const bool here = state & ITEM_HERE, ready = state & ITEM_READY, held = state & ITEM_HELD;
    const bool choice = kind == PIECE_CHOICE;
    if (kind == PIECE_LINE) {
        if (held)
            box(s, b, BRIGHT);
        if (here)
            frame(s, b, RING, RING);
        piece_letters(s, b.x + 7, b.y + (b.h - 7) / 2, size, 0, held ? BRIGHT + 3 : here ? TEXT : STONE + 3, name);
        return;
    }
    Style style = STYLE(GOLD);
    if (kind != PIECE_BUTTON)
        style = STYLE(STONE);
    if (held || (here && ready && !choice))
        style = STYLE(BRIGHT);
    if (!ready && !held)
        style = STYLE(DIM);
    if (choice && !held)
        style.ink = FAINT;
    if (here)
        frame(s, (Rect){b.x - 3, b.y - 3, b.w + 6, b.h + 6}, RING, RING);
    piece_plaque(s, b, style, held);
    // With letters twice as large there are lines below them.
    const int x = b.x + b.w / 2 + 1 - piece_wide(size, 0, name) / 2, y = b.y + (size > 1 ? 10 : (b.h - 7) / 2);
    if (!choice && style.fill != STONE)
        piece_letters(s, x + 1, y + 1, size, 0, style.light, name);
    piece_letters(s, x, y, size, 0, style.ink, name);
}

void piece_panel(Surface s, Rect b, const char *heading) {
    piece_plaque(s, b, STYLE(STONE), false);
    box(s, (Rect){b.x + 2, b.y + 2, b.w - 4, 15}, GOLD);
    box(s, (Rect){b.x + 2, b.y + 17, b.w - 4, 1}, GOLD + 2);
    const int x = b.x + (b.w - piece_wide(1, 2, heading)) / 2;
    piece_letters(s, x + 1, b.y + 7, 1, 2, GOLD + 1, heading);
    piece_letters(s, x, b.y + 6, 1, 2, GOLD + 3, heading);
}

// Where a line of at most columns ends, broken between words; the next one
// begins at *rest.
static int line_end(const char *label, int columns, const char **rest) {
    int end = 0, count = 0, space = 0;
    for (; label[end] && count <= columns; end++) {
        if (label[end] == ' ')
            space = end;
        count += ((unsigned char)label[end] & 0xc0) != 0x80;
    }
    if (count > columns) // the character at end - 1 is too much
        for (end = space ? space : end - 1; !space && ((unsigned char)label[end] & 0xc0) == 0x80;)
            end--;
    *rest = label + end;
    while (**rest == ' ')
        ++*rest;
    return end;
}

// Gives the row below it.
int piece_paragraph(Surface s, int x, int y, int columns, int color, const char *label) {
    for (const char *rest; *label; y += 11, label = rest) {
        char line[512];
        snprintf(line, sizeof line, "%.*s", line_end(label, columns, &rest), label);
        piece_words(s, x, y, color, line);
    }
    return y;
}

// The end of a name that is too long for its place, as dots and what fits.
void piece_folder(char *out, size_t room, int columns, const char *folder) {
    const char *tail = folder;
    int count = small_columns(folder);
    if (count > columns)
        for (int skip = count - columns + 3; skip > 0; tail++)
            if (((unsigned char)tail[1] & 0xc0) != 0x80)
                skip--;
    snprintf(out, room, "%s%s", tail == folder ? "" : "...", tail);
}

// The dark bar at the bottom: where things are on the left, the keys on the
// right; or what there is to say, in as many lines as it takes.
void piece_bar(Surface s, const char *message, const char *where, const char *path, const char *keys) {
    enum { MARGIN = 12, ROW = 11 };
    const int columns = (s.width - 2 * MARGIN) / 6;
    int lines = 1;
    const char *rest = message;
    if (*rest)
        for (lines = 0; *rest; lines++)
            line_end(rest, columns, &rest);
    const int top = s.height - 5 - ROW * lines;
    box(s, (Rect){0, top, s.width, s.height - top}, BAR);
    box(s, (Rect){0, top, s.width, 1}, GOLD);
    const int keys_at = s.width - MARGIN - 6 * small_columns(keys) + 1;
    if (*message) {
        piece_paragraph(s, MARGIN, top + 5, columns, HARVEST, message);
        if (MARGIN + 6 * small_columns(message) + 18 <= keys_at)
            piece_words(s, keys_at, top + 5, BAR_TEXT, keys);
        return;
    }
    char name[1024], line[1200];
    piece_folder(name, sizeof name, columns - small_columns(keys) - small_columns(where) - 3, path);
    snprintf(line, sizeof line, "%s%s", where, name);
    piece_words(s, MARGIN, top + 5, BAR_TEXT, line);
    piece_words(s, keys_at, top + 5, BAR_TEXT, keys);
}

// The game's title when there are its files, the launcher's own until then.
void piece_title(Surface s, uint8_t *colors) {
    enum { Y = 12, WIDTH = RIGHT - LEFT, UNDER = 60 };
    static const char harvest[] = "S E C O N D   H A R V E S T", name[] = "DUNE II";
    static Title of_game;
    static const uint8_t *read_from;
    int count;
    const StoreFile *intro =
        store_file(store_files(FILES_V100, &count) ? FILES_V100 : FILES_V107, "INTRO.PAK");
    if (!intro)
        read_from = NULL;
    else if (intro->data != read_from) {
        read_from = intro->data;
        title_read(intro, &of_game);
    }
    const bool own = !intro || !of_game.width;
    for (int i = 1; i < TITLE_COLORS && !own; i++) {
        memcpy(colors + 4 * (TITLE + i), of_game.colors[i], 3);
        colors[4 * (TITLE + i) + 3] = 255;
    }
    const int x = LEFT + (WIDTH - (own ? piece_wide(5, 0, name) : of_game.width)) / 2;
    for (int shade = 1; shade >= 0; shade--)
        if (own)
            piece_letters(s, x + shade, Y + shade, 5, 0, shade ? SHADE : OWN_TITLE, name);
        else
            for (int i = 0; i < of_game.width * of_game.height; i++)
                if (of_game.pixels[i])
                    dot(s, x + i % of_game.width + shade, Y + i / of_game.width + shade,
                        shade ? SHADE : TITLE + of_game.pixels[i]);
    const int middle = LEFT + WIDTH / 2;
    piece_centred(s, middle + 1, UNDER + 1, HARVEST_SHADE, harvest);
    piece_centred(s, middle, UNDER, HARVEST, harvest);
}
