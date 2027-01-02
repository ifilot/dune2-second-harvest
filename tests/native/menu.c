// The launcher's menu without a window: menu.c, and look.c for its places.
#include "app/blur.h"
#include "app/look.h"
#include "app/settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_folder(path) _mkdir(path)
#else
#include <sys/stat.h>
#define make_folder(path) mkdir(path, 0777)
#endif

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            fprintf(stderr, "Failed at %d: %s\n", __LINE__, #test);                                \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

// The engines themselves are no part of this: what the last one was given.
static const char *given[80];
static int play(const HostCall *call) {
    memset(given, 0, sizeof given);
    for (int i = 0; i < call->argc; i++)
        given[i] = call->argv[i];
    return call->argv[call->argc] ? -9 : call->argc;
}
int classic100_host_play(const HostCall *call) { return play(call); }
int classic107_host_play(const HostCall *call) { return play(call); }
int enhanced_host_play(const HostCall *call) { return play(call); }
static bool was_given(const char *word) {
    for (int i = 0; given[i]; i++)
        if (!strcmp(given[i], word))
            return true;
    return false;
}

static uint8_t pixels[LOOK_WIDTH * LOOK_HEIGHT + 1], larger[900 * 500 + 1];
static bool drawn_in(const Menu *m, uint8_t *in, int width, int height) {
    in[width * height] = 37;
    look_draw(m, (Surface){width, height, width, in});
    return in[width * height] == 37;
}

// In the smallest window as in a larger one, and there nothing stands where the
// bar of the smallest would hide it, however long its message is.
static bool drawn(const Menu *m) {
    const int free_rows = m->page == PAGE_FILES ? LOOK_HEIGHT - 16 : LOOK_HEIGHT - 38;
    if (!drawn_in(m, pixels, LOOK_WIDTH, LOOK_HEIGHT) || !drawn_in(m, larger, 900, 500))
        return false;
    for (int y = 0; y < free_rows; y++)
        if (memcmp(pixels + y * LOOK_WIDTH, larger + y * 900, LOOK_WIDTH))
            return false;
    for (int i = free_rows * 900; i < (500 - 38) * 900; i++)
        if (larger[i])
            return false;
    return true;
}

// The pixels in the colour of the game's title or of our own.
static int covered(const uint8_t color[3]) {
    int count = 0;
    for (int i = 0; i < LOOK_WIDTH * LOOK_HEIGHT; i++)
        count += pixels[i] && !memcmp(look_colors + 4 * pixels[i], color, 3);
    return count;
}

static void at(Menu *m, MenuItem item) {
    m->page = menu_page(item);
    m->item = item;
}

static void press(Menu *m, MenuItem item) { menu_point(m, item, true); }

static int unlinked; // files_try has to say so before it links
static void unlink_files(void) { unlinked++; }

int main(void) {
    static Menu m;
    Rect v = viewport(1920, 1080, 320, 200);
    CHECK(v.x == 160 && v.y == 40 && v.w == 1600 && v.h == 1000);
    CHECK(logical_point(v, 320, 200, (Point){159, 40}).x < 0);
    CHECK(logical_point(v, 320, 200, (Point){1759, 1039}).x == 319);
    CHECK(logical_point(v, 320, 200, (Point){1760, 1039}).x < 0);
    CHECK(logical_point(viewport(0, 0, 320, 200), 320, 200, (Point){0, 0}).x < 0);

    // The picture for a window: whole dots, and no more than one of them is
    // left over at an edge.
    static const int sizes[][5] = {{640, 360, 1, 640, 360},   {1280, 800, 2, 640, 400},
                                   {1366, 768, 2, 683, 384},  {1920, 1080, 3, 640, 360},
                                   {2560, 1440, 4, 640, 360}, {3840, 2160, 6, 640, 360},
                                   {300, 200, 1, 640, 360},   {960, 600, 1, 960, 600}};
    for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
        const int *a = sizes[i];
        const Point size = look_size(a[0], a[1]);
        CHECK(look_scale(a[0], a[1]) == a[2] && size.x == a[3] && size.y == a[4]);
    }
    for (int w = LOOK_WIDTH; w < 4000; w += 37)
        for (int h = LOOK_HEIGHT; h < 2300; h += 31) {
            const int scale = look_scale(w, h);
            const Point size = look_size(w, h);
            v = viewport(w, h, size.x, size.y);
            CHECK(v.w == size.x * scale && v.h == size.y * scale && w - v.w < scale &&
                  h - v.h < scale);
        }

    // White stays white, and a point keeps its sum but for the rounding.
    static uint8_t sharp[3 * 64 * 40], soft[sizeof sharp];
    memset(sharp, 255, sizeof sharp);
    blur(sharp, soft, 64, 40, 1.3f);
    CHECK(!memcmp(sharp, soft, sizeof soft));
    memset(sharp, 0, sizeof sharp);
    sharp[3 * (20 * 64 + 30) + 1] = 255;
    blur(sharp, soft, 64, 40, 1.3f);
    int sum = 0;
    for (int i = 0; i < 64 * 40; i++) {
        CHECK(!soft[3 * i] && !soft[3 * i + 2]);
        sum += soft[3 * i + 1];
    }
    CHECK(sum > 235 && sum < 275 && soft[3 * (20 * 64 + 30) + 1] < 40);
    CHECK(soft[3 * (20 * 64 + 28) + 1] == soft[3 * (22 * 64 + 30) + 1]);
    // Only the blocks that have changed: the same as all of it, at the edges
    // too, and not without one of those blocks.
    static uint8_t part[sizeof sharp];
    for (int strength = 1; strength <= 3; strength++) {
        for (size_t i = 0; i < sizeof sharp; i++)
            sharp[i] = (uint8_t)(i * i >> 5);
        blur(sharp, part, 64, 40, (float)strength);
        for (int block = 0; block < 40; block++) {
            uint8_t changed[40] = {0};
            changed[block] = 1;
            for (int y = 0; y < 8; y++)
                for (int i = 0; i < 24; i++)
                    sharp[3 * ((block / 8 * 8 + y) * 64 + block % 8 * 8) + i] ^= 0xb7;
            blur(sharp, soft, 64, 40, (float)strength);
            CHECK(memcmp(part, soft, sizeof soft));
            blur_changed(sharp, part, 64, 40, (float)strength, changed);
            CHECK(!memcmp(part, soft, sizeof soft));
        }
    }

    // Every item has a place on its page, and the arrows lead to all of them.
    m.questions = true;
    menu_open(&m, true, "");
    CHECK(m.page == PAGE_TOP && m.item == TOP_CLASSIC && m.version == find_engine("classic100"));
    bool places[MENU_ITEMS] = {0}, reached[MENU_ITEMS] = {0};
    for (int round = 0; round < 2 * PAGE_FILES; round++) {
        const MenuPage page = round % PAGE_FILES;
        choices.opponents = round < PAGE_FILES ? 3 : 2; // with 3 there is no item for one more
        m.page = page;
        for (int y = 0; y < LOOK_HEIGHT; y++)
            for (int x = 0; x < LOOK_WIDTH; x++) {
                MenuItem item = look_item(&m, (Point){x, y});
                CHECK(item == NO_ITEM || (item < MENU_ITEMS && menu_page(item) == page));
                if (item != NO_ITEM)
                    places[item] = true;
            }
        MenuItem first = 0;
        while (menu_page(first) != page)
            first++;
        reached[first] = true;
        for (int round = 0; round < MENU_ITEMS; round++)
            for (MenuItem i = 0; i < MENU_ITEMS; i++)
                for (MenuKey key = KEY_UP; reached[i] && key <= KEY_RIGHT; key++) {
                    Menu there = m;
                    at(&there, i);
                    menu_key(&there, key);
                    CHECK(menu_page(there.item) == menu_page(i) && there.page == menu_page(i));
                    reached[there.item] = true;
                }
    }
    m.page = PAGE_FILES;
    CHECK(look_item(&m, (Point){100, 110}) == NO_ITEM);
    for (MenuItem i = 0; i < MENU_ITEMS; i++) {
        CHECK(places[i] && reached[i] && *menu_name(&m, i));
        at(&m, i);
        const char *path;
        CHECK(small_columns(menu_where(&m, &path)) + small_columns(menu_keys(&m)) + 23 <=
              (LOOK_WIDTH - 24) / 6);
        CHECK(*menu_keys(&m) && drawn(&m));
    }
    choices.opponents = 1;
    // What is said about a version has room in its line and in its panel.
    for (int i = 0; i < engine_count; i++) {
        const Engine *e = engines + i;
        int lines = 0;
        for (; e->lines[lines]; lines++)
            CHECK(strlen(e->lines[lines]) <= 41);
        CHECK(lines > 0 && lines <= 6 && strlen(e->about) <= 34 && strlen(e->note) <= 80);
    }

    // Without the files of the game Classic asks for them.
    CHECK(engine_count == 3 && !find_engine("stock100") && !find_engine("first100") &&
          !find_engine(NULL));
    menu_open(&m, true, "");
    static const uint8_t red[] = {150, 0, 0}, own[] = {190, 24, 16};
    CHECK(drawn(&m) && covered(own) > 1500 && !covered(red));
    CHECK(!menu_ready(&m, TOP_CLASSIC) && !menu_ready(&m, TOP_ENHANCED));
    press(&m, TOP_ENHANCED); // and so does Enhanced
    CHECK(m.page == PAGE_FILES && !m.launch);
    files_type(&m, 27);
    CHECK(m.page == PAGE_TOP && m.item == TOP_ENHANCED);
    press(&m, TOP_CLASSIC);
    CHECK(m.page == PAGE_FILES && !m.launch && drawn(&m));
    menu_key(&m, KEY_ACCEPT);
    CHECK(m.page == PAGE_FILES);
    files_type(&m, 27);
    CHECK(m.page == PAGE_TOP && !*m.message);
    at(&m, CLASSIC_PLAY);
    menu_key(&m, KEY_ACCEPT);
    CHECK(m.page == PAGE_FILES && *m.message && !m.launch);
    files_type(&m, 27);
    CHECK(m.page == PAGE_CLASSIC);
    menu_open(&m, false, "why");
    CHECK(m.page == PAGE_FILES && !strcmp(m.message, "why"));
    files_type(&m, 0xe9);
    files_type(&m, 'x');
    CHECK(!strcmp(m.path, "\xc3\xa9x") && drawn(&m));
    files_type(&m, 8);
    files_type(&m, 8);
    CHECK(!*m.path);
    files_paste(&m, "nowhere at all\r\nsecond line");
    CHECK(!strcmp(m.path, "nowhere at all"));
    files_type(&m, 13);
    CHECK(m.page == PAGE_FILES && *m.message && !strcmp(m.path, "nowhere at all"));
    for (int i = 0; i < 200; i++)
        files_type(&m, 0x416);
    CHECK(drawn(&m));
    memset(m.message, 'w', sizeof m.message - 1); // the longest there can be
    m.message[90] = ' ';
    CHECK(drawn(&m));
    m.page = PAGE_CLASSIC;
    CHECK(drawn(&m));
    *m.message = 0;

    // A folder the first time: the question about the screen, once.
    const char *game = getenv("DUNE2_GAME");
    CHECK(game);
    m.ask_screen = true;
    m.unlink = unlink_files;
    unlinked = 0;
    files_try(&m, game);
    CHECK(unlinked == 1 && m.page == PAGE_SCREEN && drawn(&m));
    // The message says that nothing can be remembered here, else it would be this.
    CHECK(strstr(m.message, "second-harvest.cfg") &&
          !strcmp(menu_found(), "1.0.0 found; 1.0.7 is made from it"));
    press(&m, TOP_EXIT); // of another page
    CHECK(m.page == PAGE_SCREEN && !m.quit);
    press(&m, ASK_FULL);
    CHECK(m.page == PAGE_TOP && m.full_screen && choices.full_screen == 1 && !m.ask_screen);
    CHECK(drawn(&m) && covered(red) > 1500 && !covered(own));
    press(&m, TOP_SETTINGS);
    CHECK(m.page == PAGE_SETTINGS && menu_holds(&m, FULL_ON) && !menu_holds(&m, FULL_OFF));
    press(&m, FULL_OFF);
    CHECK(!m.full_screen && choices.full_screen == 0 && menu_holds(&m, FULL_OFF));
    press(&m, FILES_CHANGE);
    files_try(&m, game);
    CHECK(m.page == PAGE_SETTINGS && drawn(&m));
    menu_key(&m, KEY_BACK);
    CHECK(m.page == PAGE_TOP && m.item == TOP_SETTINGS);
    Menu asked = m;
    asked.ask_screen = true;
    menu_open(&asked, true, "");
    CHECK(asked.page == PAGE_SCREEN);
    menu_key(&asked, KEY_BACK);
    CHECK(asked.page == PAGE_TOP && !asked.ask_screen && !asked.full_screen && !asked.quit);

    // Enhanced has a page for the match, and is no version of Classic.
    CHECK(menu_ready(&m, TOP_ENHANCED) && !menu_choice(TOP_ENHANCED));
    const Engine *version = m.version;
    press(&m, TOP_ENHANCED);
    CHECK(m.page == PAGE_ENHANCED && m.item == ENHANCED_PLAY && !m.launch && drawn(&m));
    CHECK(menu_holds(&m, MAP_ITEMS) && !strcmp(menu_name(&m, MAP_ITEMS), "Random map") && !strcmp(menu_name(&m, HOUSE_ITEM), "ATREIDES") &&
          !strcmp(menu_name(&m, SIDE_ITEM), "64 BY 64") && !strcmp(menu_name(&m, CREDIT_ITEM), "2500") &&
          !strcmp(menu_name(&m, FOG_ITEM), "STAYS VISIBLE") && !strcmp(menu_name(&m, WORM_ITEM), "ON"));
    CHECK(menu_there(OTHER_ITEMS) && !menu_there(OTHER_ITEMS + OTHER_REMOVE) && !menu_there(OTHER_ITEMS + OTHER_EACH) && menu_there(OTHER_ADD));
    CHECK(!strcmp(menu_name(&m, OTHER_ITEMS), "ANY HOUSE") && !strcmp(menu_name(&m, OTHER_ITEMS + OTHER_DIFFICULTY), "NORMAL") &&
          !strcmp(menu_name(&m, OTHER_ITEMS + OTHER_TEAM), "TEAM 2"));
    // From one panel to the other and back.
    at(&m, MAP_ITEMS + 2);
    menu_key(&m, KEY_RIGHT);
    CHECK(menu_aside(m.item));
    menu_key(&m, KEY_DOWN);
    menu_key(&m, KEY_UP);
    CHECK(menu_aside(m.item));
    for (int i = 0; i < 4; i++)
        menu_key(&m, KEY_LEFT);
    CHECK(!menu_aside(m.item));
    // One of the maps is held; only a random one has a size to choose.
    for (MenuItem i = MAP_ITEMS + MAP_COUNT; i >= MAP_ITEMS; i--) {
        press(&m, i);
        int held = 0;
        for (MenuItem k = MATCH_FIRST; k < MATCH_END; k++)
            held += menu_holds(&m, k);
        CHECK(held == 1 && menu_holds(&m, i) && choices.map == (int)(i - MAP_ITEMS) && menu_there(SIDE_ITEM) == !choices.map && drawn(&m));
        CHECK(!choices.map || (!strcmp(menu_name(&m, i), maps[choices.map - 1].name) && strlen(maps[choices.map - 1].about) <= 88));
    }
    // Opponents come and go; the settings of the others stay with them.
    press(&m, OTHER_ADD);
    CHECK(choices.opponents == 2 && m.item == OTHER_ITEMS + OTHER_EACH && drawn(&m));
    press(&m, OTHER_ADD);
    CHECK(choices.opponents == 3 && m.item == OTHER_ITEMS + 2 * OTHER_EACH && !menu_there(OTHER_ADD) && drawn(&m));
    press(&m, OTHER_ITEMS + OTHER_EACH); // the second is Harkonnen now
    press(&m, OTHER_ITEMS + OTHER_REMOVE);
    CHECK(choices.opponents == 2 && choices.others[0].house == 0 && choices.others[0].team == 3 && choices.others[1].team == 4 &&
          m.item == OTHER_ITEMS && drawn(&m));
    press(&m, OTHER_ITEMS + OTHER_EACH + OTHER_REMOVE);
    CHECK(choices.opponents == 1 && m.item == OTHER_ADD);
    press(&m, OTHER_ITEMS + OTHER_REMOVE); // the last one stays
    CHECK(choices.opponents == 1);
    press(&m, OTHER_ADD);
    press(&m, OTHER_ADD);
    CHECK(choices.others[0].team == 3 && choices.others[1].team == 4 && choices.others[2].team == 2);
    // Each field goes through all its values, back to where it was.
    int fields = 0;
    for (MenuItem i = MATCH_FIRST; i < MATCH_END; i++) {
        if (!menu_field(i))
            continue;
        char before[24];
        snprintf(before, sizeof before, "%s", menu_name(&m, i));
        int values = 0;
        do {
            press(&m, i);
            values++;
            CHECK(!menu_choice(i) && !m.launch && m.page == PAGE_ENHANCED && m.item == i && drawn(&m) && values <= MATCH_CHOICES);
        } while (strcmp(before, menu_name(&m, i)));
        CHECK(values == (i == SIDE_ITEM || i == CREDIT_ITEM ? 4 : i == FOG_ITEM || i == WORM_ITEM ? 2
                         : i > HOUSE_ITEM && i < OTHER_ADD && (i - OTHER_ITEMS) % OTHER_EACH != OTHER_DIFFICULTY ? 4 : 3));
        fields++;
    }
    CHECK(fields == 5 + 3 * MATCH_OTHERS);
    // Nobody to fight.
    for (int i = 0; i < MATCH_OTHERS; i++)
        while (choices.others[i].team != 1)
            press(&m, OTHER_ITEMS + OTHER_EACH * i + OTHER_TEAM);
    press(&m, ENHANCED_PLAY);
    CHECK(!m.launch && *m.message && drawn(&m));
    press(&m, OTHER_ITEMS + OTHER_TEAM);
    press(&m, ENHANCED_PLAY);
    CHECK(m.launch == find_engine("enhanced") && m.launch == &enhanced && m.version == version &&
          m.page == PAGE_ENHANCED);
    CHECK(!choices.saved);
    m.launch = NULL;
    // The saved matches: none, then one and one that is damaged.
    CHECK(engine_saves("none", "menu-matches"));
    const SavedHead head = {.house = 2, .opponents = 3, .difficulty = 1, .side = 256, .seconds = 3725, .when = 1767100000};
    char reason[STORE_REASON], folder[STORE_PATH + 16];
    size_t size;
    engine_folder(&enhanced, folder);
    remove("menu-matches/enhanced/match-3.save");
    remove("menu-matches/enhanced/match-5.save");
    press(&m, ENHANCED_LOAD);
    CHECK(m.page == PAGE_SAVED && m.item == SAVED_BACK && drawn(&m));
    for (int i = 0; i < SAVED_PLACES; i++) {
        press(&m, SAVED_FIRST + i);
        CHECK(!menu_ready(&m, SAVED_FIRST + i) && !m.launch && m.page == PAGE_SAVED && strstr(menu_name(&m, SAVED_FIRST + i), "empty"));
    }
    menu_key(&m, KEY_BACK);
    CHECK(m.page == PAGE_ENHANCED && m.item == ENHANCED_LOAD);
    make_folder("menu-matches");
    CHECK(saved_write(folder, 3, &head, (const uint8_t *)"12345", 5) && saved_write(folder, 5, &head, (const uint8_t *)"12345", 5));
    FILE *f = fopen("menu-matches/enhanced/match-5.save", "r+b");
    CHECK(f && !fseek(f, -1, SEEK_END) && fputc('6', f) == '6' && !fclose(f));
    press(&m, ENHANCED_LOAD);
    CHECK(m.item == SAVED_FIRST + 2 && menu_ready(&m, SAVED_FIRST + 2) && drawn(&m));
    CHECK(!strncmp(menu_name(&m, SAVED_FIRST + 2), "3   Ordos against 3, normal   map 256   1:02:05   20", 52));
    SavedHead mixed = head;
    mixed.difficulty = 3;
    mixed.teams = true;
    char line[SAVED_TEXT];
    CHECK(saved_write(folder, 6, &mixed, (const uint8_t *)"12345", 5) && saved_line(folder, 6, line));
    CHECK(!strncmp(line, "6   Ordos in teams, mixed   map 256", 35) && !remove("menu-matches/enhanced/match-6.save"));
    CHECK(strlen(menu_name(&m, SAVED_FIRST + 2)) * 6 < 440 - 8 - 5 * 6); // look.c, ROW_WIDTH
    press(&m, SAVED_FIRST + 4);
    CHECK(!m.launch && *m.message && m.page == PAGE_SAVED && drawn(&m));
    press(&m, SAVED_FIRST + 2);
    CHECK(m.launch == &enhanced && choices.saved == 3 && m.page == PAGE_ENHANCED && !*m.message);
    m.launch = NULL;
    uint8_t *data = saved_read(folder, 3, &size, reason);
    CHECK(data && size == 5 && !memcmp(data, "12345", 5));
    free(data);
    CHECK(!saved_read(folder, 5, &size, reason) && *reason && !saved_read(folder, 6, &size, reason));
    press(&m, ENHANCED_PLAY);
    CHECK(m.launch == &enhanced && !choices.saved);
    m.launch = NULL;
    press(&m, ENHANCED_BACK);
    CHECK(m.page == PAGE_TOP && m.item == TOP_ENHANCED);
    snprintf(choices.engine, sizeof choices.engine, "enhanced");
    menu_open(&m, true, "");
    CHECK(m.version == engines);
    press(&m, TOP_CLASSIC);
    CHECK(m.page == PAGE_CLASSIC && m.item == CLASSIC_PLAY && menu_ready(&m, CLASSIC_107));

    // A version, with the questions and without.
    CHECK(engine_saves("none", "menu-saves"));
    engine_option("--mute");
    static const MenuItem versions[] = {CLASSIC_107, CLASSIC_107PLUS, CLASSIC_100};
    static const char *const ids[] = {"classic107", "classic107plus", "classic100"};
    for (int i = 0; i < 3; i++) {
        press(&m, versions[i]);
        CHECK(!m.launch && menu_holds(&m, versions[i]) && !menu_holds(&m, versions[(i + 1) % 3]));
        CHECK(!strcmp(choices.engine, m.version->id));
        for (int on = 0; on < 2; on++) {
            press(&m, on ? QUESTIONS_ON : QUESTIONS_OFF);
            CHECK(m.questions == on && choices.questions == on &&
                  menu_holds(&m, on ? QUESTIONS_ON : QUESTIONS_OFF));
            press(&m, CLASSIC_PLAY);
            const bool plus = versions[i] == CLASSIC_107PLUS;
            char saves[64];
            snprintf(saves, sizeof saves, "menu-saves/%s", ids[i]);
            CHECK(m.launch == find_engine(ids[i]) && m.page == PAGE_CLASSIC);
            CHECK(engine_play(m.launch, NULL, NULL, m.questions) == 5 - on + 2 * plus);
            CHECK(was_given("--no-manual-questions") == !on && was_given("--mute") &&
                  was_given("--saves") && was_given(saves));
            CHECK(was_given("--repeating-reinforcements") == plus &&
                  was_given("--slabs-stop-decay") == plus);
            // The bar says where that is.
            const char *path;
            CHECK(!strcmp(menu_where(&m, &path), "Saved games: ") && !strcmp(path, saves));
            CHECK(drawn(&m));
            m.launch = NULL;
        }
    }
    snprintf(choices.engine, sizeof choices.engine, "classic107");
    menu_open(&m, true, "");
    CHECK(m.version == find_engine("classic107"));
    snprintf(choices.engine, sizeof choices.engine, "stock100"); // an old word
    menu_open(&m, true, "");
    CHECK(m.version == find_engine("classic100"));
    menu_key(&m, KEY_BACK);
    CHECK(m.quit);
    m.quit = false;
    press(&m, TOP_EXIT);
    CHECK(m.quit);

    // A folder of v1.07, with one of v1.0 still in the settings that is gone;
    // then both.
    const char *newer = getenv("DUNE2_GAME_V107"), *path;
    store_clear();
    CHECK(!*menu_folder() && !strcmp(menu_found(), "Nothing found"));
    if (newer) {
        m.page = PAGE_SETTINGS;
        files_try(&m, newer);
        CHECK(!strcmp(menu_found(), "1.0.7 found; 1.0.0 is made from it") && drawn(&m));
        CHECK(!strcmp(menu_folder(), settings_folder(FILES_V107)) &&
              strcmp(menu_folder(), settings_folder(FILES_V100)));
        m.page = PAGE_TOP;
        CHECK(!strcmp(menu_where(&m, &path), "Game files: ") && !strcmp(path, menu_folder()));
        for (int i = 0; i < engine_count; i++)
            CHECK(!*engine_missing(engines + i));
        m.page = PAGE_FILES;
        CHECK(drawn(&m));
        files_try(&m, game);
        CHECK(!strcmp(menu_found(), "1.0.0 and 1.0.7 found"));
        CHECK(!strcmp(menu_folder(), settings_folder(FILES_V100)));
    } else
        puts("NOT RUN: a folder of v1.07 (DUNE2_GAME_V107)");
    store_clear();
    return 0;
}
