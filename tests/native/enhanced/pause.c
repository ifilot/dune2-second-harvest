// The menu of a match, as a player goes through it with the keys and the mouse:
// each page fits the smallest window, each button does what its name says, and
// nothing is lost without a question. Needs nothing of the game.
#include "pause.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            fprintf(stderr, "Failed at %d: %s\n", __LINE__, #test);                                \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

static const char folder[] = "pause-check";

static int item(const Pause *p, const char *name) {
    PauseItem items[PAUSE_ITEMS];
    const int count = pause_items(p, items);
    for (int i = 0; i < count; i++)
        if (!strcmp(items[i].name, name))
            return i;
    return -1;
}

// Where an item is in the window; found by looking for it, as the eye does.
static bool click(Pause *p, const View *v, const char *name, PauseDo *what) {
    const Surface s = v->layers[LAYER_MENU].picture;
    const int wanted = item(p, name), before = p->chosen;
    for (int y = 0; y < s.height; y += 4)
        for (int x = 0; x < s.width; x += 4) {
            p->chosen = -1;
            pause_point(p, v, (Point){x, y});
            if (p->chosen == wanted && wanted >= 0) {
                *what = pause_click(p, v, (Point){x, y});
                return true;
            }
        }
    p->chosen = before;
    return false;
}

static PauseDo enter(Pause *p, const char *name) {
    p->chosen = item(p, name);
    return p->chosen < 0 ? DO_NOTHING : pause_key(p, PAUSE_ENTER);
}

// Everything is in the picture, no two buttons lie over each other, a text fits
// its button, and the arrows get everywhere.
static bool page(Pause *p, View *v) {
    PauseItem items[PAUSE_ITEMS];
    const int count = pause_items(p, items);
    pause_paint(p, v);
    const Layer *l = v->layers + LAYER_MENU;
    const Surface s = l->picture;
    CHECK(count > 0 && s.width * l->scale >= v->width && s.height * l->scale >= v->height);
    // The panel ends beside the edges, and above the bar with the keys.
    int border = 0, bar = 0, first = s.width, last = 0;
    while (bar < s.height && s.pixels[bar * s.pitch] == s.pixels[0]) bar++;
    CHECK(bar < s.height && bar >= s.height - 30);
    for (int y = 0; y < bar; y++)
        border += s.pixels[y * s.pitch + s.width - 1] != s.pixels[0];
    for (int x = 0; x < s.width; x++)
        border += s.pixels[x] != s.pixels[0] || s.pixels[(bar - 1) * s.pitch + x] != s.pixels[0];
    CHECK(!border);
    for (int y = 0; y < bar; y++)
        for (int x = 0; x < s.width; x++)
            if (s.pixels[y * s.pitch + x] != s.pixels[0])
                first = x < first ? x : first, last = x > last ? x : last;
    CHECK(abs(first - (s.width - 1 - last)) <= 1); // in the middle
    for (int i = 0; i < count; i++) {
        CHECK(6 * small_columns(items[i].name) <= items[i].place.w - 4);
        for (int k = 0; k < i; k++) {
            const Rect a = items[i].place, b = items[k].place;
            CHECK(a.x >= b.x + b.w || b.x >= a.x + a.w || a.y >= b.y + b.h || b.y >= a.y + a.h);
        }
    }
    bool reached[PAUSE_ITEMS] = {0};
    const int chosen = p->chosen;
    reached[0] = true;
    for (int round = 0; round < count; round++)
        for (int i = 0; i < count; i++)
            for (PauseKey key = PAUSE_UP; reached[i] && key <= PAUSE_RIGHT; key++) {
                p->chosen = i;
                CHECK(pause_key(p, key) == DO_NOTHING && p->chosen >= 0 && p->chosen < count);
                reached[p->chosen] = true;
            }
    p->chosen = chosen;
    for (int i = 0; i < count; i++)
        CHECK(reached[i]);
    return true;
}

static bool save_one(int place) {
    const SavedHead head = {.house = 0, .opponents = 3, .difficulty = 1, .side = 256, .seconds = 39999, .when = 1767100000};
    return saved_write(folder, place, &head, (const uint8_t *)"match", 5);
}

static bool in_window(int width, int height) {
    View v = {.width = width, .height = height};
    Pause p = {.folder = folder, .kept = true, .speed = 1, .music = 6, .sound = 10};
    PauseDo what;
    char path[64];
    for (int i = 1; i <= SAVED_PLACES; i++) {
        snprintf(path, sizeof path, "%s/match-%d.save", folder, i);
        remove(path);
    }
    pause_paint(&p, &v);
    CHECK(!v.layers[LAYER_MENU].picture.width);
    // The first page, and back.
    pause_open(&p, PAUSE_MENU, false);
    CHECK(page(&p, &v) && item(&p, "RESTART") > 0 && item(&p, "ANOTHER MATCH") < 0);
    CHECK(click(&p, &v, "CONTINUE", &what) && what == DO_NOTHING && p.page == PAUSE_OFF);
    pause_open(&p, PAUSE_MENU, false);
    pause_key(&p, PAUSE_BACK);
    CHECK(p.page == PAUSE_OFF);
    // Beside the panel nothing happens.
    pause_open(&p, PAUSE_MENU, false);
    CHECK(pause_click(&p, &v, (Point){1, 1}) == DO_NOTHING && p.page == PAUSE_MENU);
    // Saving: a free place at once, a taken one after a question.
    CHECK(click(&p, &v, "SAVE MATCH", &what) && p.page == PAUSE_SAVE && p.chosen == 0 && page(&p, &v));
    CHECK(click(&p, &v, "2   empty", &what) && what == DO_SAVE && p.place == 2);
    CHECK(save_one(2));
    pause_done(&p, true, "Saved in place 2.");
    CHECK(p.page == PAUSE_MENU && *p.note && page(&p, &v));
    enter(&p, "SAVE MATCH");
    CHECK(p.chosen == 0 && !*p.note && page(&p, &v));
    CHECK(pause_number(&p, 2) == DO_NOTHING && p.page == PAUSE_QUESTION && page(&p, &v));
    CHECK(p.chosen == item(&p, "BACK") && pause_key(&p, PAUSE_ENTER) == DO_NOTHING && p.page == PAUSE_SAVE && p.chosen == 1);
    CHECK(pause_number(&p, 2) == DO_NOTHING && click(&p, &v, "SAVE OVER IT", &what) && what == DO_SAVE && p.place == 2);
    pause_done(&p, false, "Not saved");
    CHECK(p.page == PAUSE_SAVE && *p.note && page(&p, &v));
    CHECK(pause_number(&p, 2) == DO_NOTHING && pause_number(&p, 3) == DO_NOTHING && pause_number(&p, 2) == DO_SAVE);
    // With its key: closes by itself.
    pause_open(&p, PAUSE_SAVE, true);
    CHECK(pause_number(&p, 1) == DO_SAVE);
    pause_done(&p, true, "Saved");
    CHECK(p.page == PAUSE_OFF);
    pause_open(&p, PAUSE_SAVE, true);
    pause_key(&p, PAUSE_BACK);
    CHECK(p.page == PAUSE_OFF);
    // Loading: only what is there. A match that is not saved is not lost at once.
    pause_open(&p, PAUSE_MENU, false);
    enter(&p, "LOAD MATCH");
    CHECK(p.page == PAUSE_LOAD && p.chosen == 1 && page(&p, &v) && pause_number(&p, 5) == DO_NOTHING && p.page == PAUSE_LOAD);
    CHECK(pause_number(&p, 2) == DO_LOAD && p.place == 2);
    p.kept = false;
    CHECK(pause_number(&p, 2) == DO_NOTHING && p.page == PAUSE_QUESTION && page(&p, &v) && enter(&p, "LOAD") == DO_LOAD);
    pause_done(&p, false, "The file is damaged.");
    CHECK(p.page == PAUSE_LOAD && *p.note && page(&p, &v));
    pause_key(&p, PAUSE_BACK);
    CHECK(p.page == PAUSE_MENU && p.chosen == item(&p, "LOAD MATCH"));
    // Leaving and beginning again.
    static const struct {
        const char *name, *verb;
        PauseDo what;
    } ends[] = {{"RESTART", "RESTART", DO_RESTART}, {"LEAVE MATCH", "LEAVE", DO_LEAVE}};
    for (int i = 0; i < 2; i++) {
        p.kept = false;
        CHECK(enter(&p, ends[i].name) == DO_NOTHING && p.page == PAUSE_QUESTION && page(&p, &v));
        pause_key(&p, PAUSE_BACK);
        CHECK(p.page == PAUSE_MENU && p.chosen == item(&p, ends[i].name));
        enter(&p, ends[i].name);
        CHECK(click(&p, &v, "SAVE FIRST", &what) && what == DO_NOTHING && p.page == PAUSE_SAVE);
        pause_key(&p, PAUSE_BACK);
        enter(&p, ends[i].name);
        CHECK(enter(&p, ends[i].verb) == ends[i].what);
        pause_open(&p, PAUSE_MENU, false);
        p.kept = true;
        CHECK(enter(&p, ends[i].name) == ends[i].what && p.page == PAUSE_MENU);
    }
    // A match that is decided can go.
    p.kept = false;
    p.result = MATCH_LOST;
    CHECK(page(&p, &v) && enter(&p, "ANOTHER MATCH") == DO_AGAIN && enter(&p, "LEAVE MATCH") == DO_LEAVE);
    // The results: only of a match that is decided. They come up by themselves,
    // and then a click that was meant for the fight does nothing.
    CHECK(item(&p, "RESULTS") < 0);
    for (int players = 2; players <= 4; players++) {
        p.results = (Results){.tick = 200000, .count = players};
        for (int i = 0; i < players; i++) {
            p.results.lines[i].house = (House)(i % HOUSES);
            p.results.lines[i].score = 999999 >> i;
            p.results.lines[i].tally = (Tally){9999999 * (i % 2), 9999 * i, 99999, 99999, 99999, 0}; // nothing at all too
        }
        pause_open(&p, PAUSE_MENU, false);
        CHECK(page(&p, &v) && click(&p, &v, "RESULTS", &what) && p.page == PAUSE_RESULTS && page(&p, &v));
        CHECK(item(&p, "LOOK AROUND") < 0 && enter(&p, "ANOTHER MATCH") == DO_AGAIN && enter(&p, "LEAVE MATCH") == DO_LEAVE);
        pause_key(&p, PAUSE_BACK);
        CHECK(p.page == PAUSE_MENU && p.chosen == item(&p, "RESULTS"));
        pause_open(&p, PAUSE_RESULTS, true);
        CHECK(p.chosen == item(&p, "LOOK AROUND") && page(&p, &v) && !pause_grows(&p));
        CHECK(enter(&p, "ANOTHER MATCH") == DO_NOTHING && enter(&p, "LOOK AROUND") == DO_NOTHING && p.page == PAUSE_RESULTS);
        bool grew = false;
        for (int i = 0; i < 100; i++) {
            pause_time(&p, .05);
            grew |= pause_grows(&p);
            CHECK(i % 9 || page(&p, &v));
        }
        CHECK(grew && !pause_grows(&p) && enter(&p, "ANOTHER MATCH") == DO_AGAIN && enter(&p, "LOOK AROUND") == DO_NOTHING);
        CHECK(p.page == PAUSE_OFF && !pause_grows(&p));
    }
    p.results = (Results){0};
    pause_open(&p, PAUSE_MENU, false);
    // How loud and how fast: up to the ends, and no further.
    CHECK(click(&p, &v, "OPTIONS", &what) && page(&p, &v));
    for (int i = 0, sound = 1; i < 4; i++) { // the first two are the music
        const bool more = i % 2;
        int *value = i / 2 ? &p.sound : &p.music;
        for (int k = 0; k < 15; k++, sound = *value) {
            const int before = *value;
            p.chosen = i;
            what = pause_key(&p, PAUSE_ENTER);
            CHECK(*value == (more ? before < VOLUME_MOST ? before + 1 : before : before ? before - 1 : 0));
            CHECK(what == (*value == before ? DO_NOTHING : DO_OPTIONS) && page(&p, &v));
        }
        CHECK(sound == (more ? VOLUME_MOST : 0));
    }
    for (int speed = 1; speed <= SPEED_MOST; speed *= 2) {
        char name[12];
        snprintf(name, sizeof name, "%d", speed);
        CHECK(click(&p, &v, name, &what) && what == DO_OPTIONS && p.speed == speed);
        PauseItem items[PAUSE_ITEMS];
        pause_items(&p, items);
        CHECK(items[item(&p, name)].held);
    }
    CHECK(click(&p, &v, "COINS", &what) && what == DO_OPTIONS && p.coins && !p.text && page(&p, &v));
    CHECK(click(&p, &v, "ORIGINAL", &what) && what == DO_OPTIONS && !p.coins && p.speed == SPEED_MOST);
    CHECK(click(&p, &v, "ON", &what) && what == DO_OPTIONS && p.text && page(&p, &v));
    CHECK(click(&p, &v, "OFF", &what) && what == DO_OPTIONS && !p.text && p.speed == SPEED_MOST);
    CHECK(click(&p, &v, "BACK", &what) && p.page == PAUSE_MENU);
    CHECK(click(&p, &v, "HELP", &what) && p.page == PAUSE_HELP && page(&p, &v) && click(&p, &v, "BACK", &what) && p.page == PAUSE_MENU);
    int lines;
    const HelpLine *help = pause_help(&lines);
    for (int i = 0; i < lines; i++)
        CHECK(small_columns(help[i].key) < HELP_KEY && small_columns(help[i].what) <= HELP_WHAT);
    free(v.layers[LAYER_MENU].picture.pixels);
    return true;
}

int main(void) {
    static const Point windows[] = {{640, 400}, {640, 480}, {1279, 719}, {1280, 720}, {1920, 1080}, {2560, 1440}};
    bool good = true;
    for (size_t i = 0; good && i < sizeof windows / sizeof *windows; i++)
        good = in_window(windows[i].x, windows[i].y);
    puts(good ? "PASS" : "FAIL");
    return !good;
}
