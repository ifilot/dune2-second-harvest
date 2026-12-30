// Saved matches: one that is loaded goes on exactly like the one that was never
// away, whatever goes on in it, and a file that is not a match is refused. Needs
// nothing of the game. Prints sums of the bytes, which are the same on every
// system (windows_check.py).
#include "app/saved.h"
#include "record.h"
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
enum { MINUTE = 60 * TICKS };

static Skirmish start(uint32_t seed, int side, int players, bool watched) {
    return skirmish_new(&(SkirmishSetup){.seed = seed, .side = side, .house = (House)(seed % 3), .players = players,
                                         .watched = watched, .difficulty = (Difficulty)(seed % DIFFICULTIES), .credits = 5000, .peace = MINUTE, .fades = seed % 2, .worms = true});
}

static Record written(Skirmish *s) {
    Record r = {0};
    if (!record_skirmish(&r, s))
        r.size = 0;
    return r;
}

static bool same(Skirmish *a, Skirmish *b) {
    Record of_a = written(a), of_b = written(b);
    const bool equal = of_a.size && of_a.size == of_b.size && !memcmp(of_a.data, of_b.data, of_a.size) &&
                       match_sum(a->match) == match_sum(b->match);
    free(of_a.data);
    free(of_b.data);
    return equal;
}

// What a save has to come through. seen: what there was in the matches that were
// saved, so that this check notices when it has become too easy.
enum { SHOTS, WRECKS, PATHS, DOCKED, STRIKES, STAGED, QUEUES, SHIPS, WALKING, FIGHTING, DEVIATED, CRUSHING, WORMS, HUNTED, ALARMED, KINDS_SEEN };
static int seen[KINDS_SEEN];
static void look(const Skirmish *s) {
    const Match *m = s->match;
    seen[SHOTS] += m->shot_count;
    seen[WRECKS] += m->blast_count;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        seen[PATHS] += u->path_count > 0;
        seen[DOCKED] += u->id && unit_inside(u);
        seen[WALKING] += u->id && u->next != NOWHERE;
        seen[FIGHTING] += u->target.kind == TARGET_UNIT;
        seen[DEVIATED] += u->deviation > 0;
        seen[CRUSHING] += u->crushes != 0;
        seen[ALARMED] += u->alarm != ALARM_NONE;
    }
    for (int i = 0; i < m->worm_count; i++) {
        seen[WORMS] += m->worms[i].there;
        seen[HUNTED] += m->worms[i].prey != 0;
    }
    for (int i = 0; i < m->building_count; i++) {
        seen[QUEUES] += m->buildings[i].queue_count > 0;
        seen[SHIPS] += m->buildings[i].id && m->buildings[i].type == BUILDING_STARPORT && m->buildings[i].due > 0;
    }
    for (int i = 0; i < s->computer_count; i++) {
        seen[STRIKES] += s->computers[i].strike_count > 0;
        seen[STAGED] += s->computers[i].stage != NOWHERE;
    }
}

// Loaded every two minutes, at every part of a round of decisions; the one that
// is loaded goes on beside the first one until the next time.
static bool goes_on(uint32_t seed, int side, int players, bool watched, int minutes) {
    Skirmish first = start(seed, side, players, watched), other = {0};
    CHECK(first.match);
    uint64_t sum = 0;
    size_t largest = 0;
    for (int i = 0; i < minutes / 2; i++) {
        for (int k = 0; k < 2 * MINUTE + i % 7; k++) {
            skirmish_tick(&first);
            if (other.match)
                skirmish_tick(&other);
            if (other.match && k % 600 == 0)
                CHECK(match_sum(first.match) == match_sum(other.match));
        }
        CHECK(!other.match || same(&first, &other));
        skirmish_free(&other);
        look(&first);
        Record r = written(&first);
        CHECK(r.size);
        r.reads = true;
        CHECK(record_skirmish(&r, &other) && r.at == r.size && !r.bad && same(&first, &other));
        for (size_t k = 0; k < r.size; k++)
            sum = (sum ^ r.data[k]) * 0x100000001b3u;
        largest = r.size > largest ? r.size : largest;
        free(r.data);
    }
    printf("map %u of %d, %d players: %d times the same; %zu bytes at most, sum %016llx\n", (unsigned)seed, side, players,
           minutes / 2, largest, (unsigned long long)sum);
    skirmish_free(&first);
    skirmish_free(&other);
    return true;
}

// What seldom happens in these matches: put there by hand.
static bool seldom(void) {
    Skirmish s = start(6, 64, 2, true), other = {0};
    CHECK(s.match && s.match->unit_count > 1);
    for (int i = 0; i < s.match->unit_count; i++) {
        Unit *u = s.match->units + i;
        u->deviation = 40 + i;
        u->crushes = 0xfffffff0u + (UnitId)i;
        u->home = i % 2;
        u->fuse = 7 * i;
        u->wild = u->second = i % 2;
    }
    for (int i = 0; i < 2; i++)
        s.match->players[i].tally = (Tally){1000 + i, 200 + i, 30 + i, 40 + i, 5 + i, -60 - i};
    s.match->units[0].warned = 2;
    Record r = written(&s);
    r.reads = true;
    CHECK(record_skirmish(&r, &other) && same(&s, &other) && other.match->units[0].warned == 2);
    for (int i = 0; i < 2; i++)
        CHECK(!memcmp(&s.match->players[i].tally, &other.match->players[i].tally, sizeof(Tally)));
    // How it went, too.
    Results results = skirmish_results(s.match), again = {0};
    Record of_results = {0};
    CHECK(results.count == 2 && results.tick == s.match->tick);
    record_results(&of_results, &results);
    of_results.reads = true;
    record_results(&of_results, &again);
    CHECK(!of_results.bad && of_results.at == of_results.size && !memcmp(&results, &again, sizeof results));
    free(of_results.data);
    for (int i = 0; i < s.match->unit_count; i++) {
        const Unit *u = other.match->units + i;
        CHECK(!u->id || (u->deviation == 40 + i && u->crushes == 0xfffffff0u + (UnitId)i && u->home == i % 2 && u->fuse == 7 * i &&
                         u->wild == i % 2 && u->second == i % 2));
    }
    free(r.data);
    skirmish_free(&s);
    skirmish_free(&other);
    return true;
}

// Cut off anywhere, or with something else in it: refused, or a match that can
// at least be played on.
static bool damaged(void) {
    Skirmish s = start(4, 64, 3, true), other = {0};
    CHECK(s.match);
    for (int i = 0; i < 14 * MINUTE; i++)
        skirmish_tick(&s);
    Record whole = written(&s);
    CHECK(whole.size);
    for (size_t size = 0; size < whole.size; size += 1 + size / 40) {
        Record part = {.data = whole.data, .size = size, .reads = true};
        CHECK(!record_skirmish(&part, &other) && part.bad && !other.match);
    }
    int refused = 0;
    enum { TIMES = 400 };
    uint32_t random = 1;
    for (int i = 0; i < TIMES; i++) {
        random = random * 1664525u + 1013904223u;
        // Half of them behind the tiles, where the units are.
        const size_t at = i % 2 ? (random >> 4) % whole.size : whole.size - 1 - (random >> 4) % (whole.size / 4);
        const uint8_t was = whole.data[at];
        whole.data[at] ^= (uint8_t)(1 << (random >> 1) % 7);
        Record r = {.data = whole.data, .size = whole.size, .reads = true};
        refused += !record_skirmish(&r, &other);
        whole.data[at] = was;
        skirmish_free(&other);
    }
    printf("%d of %d damaged matches are refused by what is in them\n", refused, TIMES);
    CHECK(refused > TIMES / 10);
    free(whole.data);
    skirmish_free(&s);
    return true;
}

// The files: the sum finds every change.
static bool files(void) {
    static const char folder[] = "saving-check", path[] = "saving-check/match-2.save";
    static const uint8_t first[] = "a match", second[] = "another one, and longer";
    const SavedHead head = {.house = HOUSE_ATREIDES, .opponents = 2, .difficulty = 2, .side = 96, .seconds = 754, .when = 1767100000};
    char line[SAVED_TEXT], reason[STORE_REASON];
    size_t size;
    remove(path);
    CHECK(!saved_there(folder, 2) && !saved_line(folder, 2, line) && !strcmp(line, "2   empty"));
    CHECK(!saved_read(folder, 2, &size, reason) && strstr(reason, "no match"));
    CHECK(saved_write(folder, 2, &head, first, sizeof first) && saved_there(folder, 2) && !saved_there(folder, 3));
    CHECK(saved_write(folder, 2, &head, second, sizeof second)); // over the other one
    uint8_t *data = saved_read(folder, 2, &size, reason);
    CHECK(data && size == sizeof second && !memcmp(data, second, size));
    free(data);
    CHECK(saved_line(folder, 2, line) && !strncmp(line, "2   Atreides against 2, hard   map 96   0:12:34   20", 52));
    uint8_t bytes[256];
    FILE *f = fopen(path, "rb");
    CHECK(f);
    const size_t all = fread(bytes, 1, sizeof bytes, f);
    fclose(f);
    CHECK(all > sizeof second && all < sizeof bytes);
    for (size_t i = 0; i < 2 * all; i++) { // each byte another one; then cut off there
        f = fopen(path, "wb");
        CHECK(f);
        bytes[i % all] ^= i < all ? 32 : 0;
        fwrite(bytes, 1, i < all ? all : i - all, f);
        fclose(f);
        bytes[i % all] ^= i < all ? 32 : 0;
        CHECK(!saved_read(folder, 2, &size, reason));
        CHECK(!strcmp(reason, i >= 8 && i < 12 ? "It was saved by another version of Enhanced." : "The file is damaged."));
        saved_line(folder, 2, line);
    }
    CHECK(!saved_write("saving-check/no/such", 2, &head, first, sizeof first));
    remove(path);
    CHECK(!saved_there(folder, 2));
    return true;
}

int main(void) {
    bool good = files() && seldom() && damaged();
    good = good && goes_on(1, 64, 2, false, 24) && goes_on(2, 64, 4, true, 40) && goes_on(3, 96, 3, true, 40) &&
           goes_on(5, 64, 3, true, 40) && goes_on(8, 128, 4, true, 40);
    static const char *const names[KINDS_SEEN] = {"shots", "explosions", "ways", "in a building", "attacks", "gathering", "queues",
                                                  "ships", "driving", "aiming", "deviated", "crushing", "worms", "hunted", "alarmed"};
    for (int i = 0; good && i < KINDS_SEEN; i++)
        printf("%s%d %s", i ? ", " : "saved with ", seen[i], names[i]);
    puts("");
    for (int i = 0; good && i < DEVIATED; i++)
        good = seen[i] > 0;
    puts(good ? "PASS" : "FAIL");
    return !good;
}
