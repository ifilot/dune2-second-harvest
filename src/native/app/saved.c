#include "saved.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define make_folder(path) _mkdir(path)
#define replace(from, to) (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) != 0)
#else
#define make_folder(path) mkdir(path, 0777)
#define replace(from, to) (!rename(from, to))
#endif

// The file: this name, the version, the numbers of the head, a sum of all that
// follows and of the head, and the match. All of it with the lowest byte first.
static const char name[8] = "SH-MATCH";
enum { VERSION_AT = 8, HEAD_AT = 12, SUM_AT = 44, HEAD = 52, FILE_MOST = 1 << 28 };
enum { PATH = STORE_PATH + 64 };

static void put(uint8_t *to, int bytes, uint64_t value) {
    for (int i = 0; i < bytes; i++)
        to[i] = (uint8_t)(value >> 8 * i);
}

static uint64_t get(const uint8_t *from, int bytes) {
    uint64_t value = 0;
    for (int i = 0; i < bytes; i++)
        value |= (uint64_t)from[i] << 8 * i;
    return value;
}

static uint64_t sum_of(const uint8_t *head, const uint8_t *data, size_t size) {
    uint64_t sum = 0xcbf29ce484222325u;
    for (int i = 0; i < SUM_AT; i++)
        sum = (sum ^ head[i]) * 0x100000001b3u;
    for (size_t i = 0; i < size; i++)
        sum = (sum ^ data[i]) * 0x100000001b3u;
    return sum;
}

static void path_of(const char *folder, int place, char path[PATH]) {
    snprintf(path, PATH, "%s/match-%d.save", folder, place);
}

bool saved_there(const char *folder, int place) {
    char path[PATH];
    struct stat s;
    path_of(folder, place, path);
    return !stat(path, &s);
}

static const char other_version[] = "It was saved by another version of Enhanced.", damaged[] = "The file is damaged.";

// What is wrong with it, or NULL.
static const char *head_of(FILE *f, uint8_t head[HEAD]) {
    if (fread(head, 1, HEAD, f) != HEAD || memcmp(head, name, sizeof name))
        return damaged;
    return get(head + VERSION_AT, 4) == SAVED_VERSION ? NULL : other_version;
}

bool saved_line(const char *folder, int place, char line[SAVED_TEXT]) {
    static const char *const houses[] = {"Harkonnen", "Atreides", "Ordos"};
    static const char *const difficulties[] = {"easy", "normal", "hard", "mixed"};
    char path[PATH], when[32] = "";
    uint8_t head[HEAD];
    path_of(folder, place, path);
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(line, SAVED_TEXT, "%d   empty", place);
        return false;
    }
    const char *wrong = head_of(f, head);
    fclose(f);
    const uint32_t house = (uint32_t)get(head + HEAD_AT, 4), difficulty = (uint32_t)get(head + HEAD_AT + 24, 4);
    const uint32_t seconds = (uint32_t)get(head + HEAD_AT + 12, 4);
    if (!wrong && (house > 2 || difficulty > 3))
        wrong = damaged;
    if (wrong) {
        snprintf(line, SAVED_TEXT, "%d   %s", place, wrong);
        return false;
    }
    const time_t saved = (time_t)get(head + HEAD_AT + 16, 8);
    const struct tm *day = localtime(&saved);
    if (day)
        strftime(when, sizeof when, "%Y-%m-%d %H:%M", day);
    char against[24] = "in teams";
    if (!get(head + HEAD_AT + 28, 4))
        snprintf(against, sizeof against, "against %u", (unsigned)get(head + HEAD_AT + 4, 4));
    snprintf(line, SAVED_TEXT, "%d   %s %s, %s   map %u   %u:%02u:%02u   %s", place, houses[house], against, difficulties[difficulty], (unsigned)get(head + HEAD_AT + 8, 4), seconds / 3600,
             seconds / 60 % 60, seconds % 60, when);
    return true;
}

uint8_t *saved_read(const char *folder, int place, size_t *size, char reason[STORE_REASON]) {
    char path[PATH];
    uint8_t head[HEAD], *data = NULL;
    path_of(folder, place, path);
    FILE *f = fopen(path, "rb");
    const char *wrong = f ? head_of(f, head) : "There is no match in this place.";
    if (!wrong) {
        const long end = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
        wrong = damaged;
        if (end > HEAD && end < FILE_MOST && !fseek(f, HEAD, SEEK_SET)) {
            *size = (size_t)end - HEAD;
            data = malloc(*size);
            if (data && fread(data, 1, *size, f) == *size && sum_of(head, data, *size) == get(head + SUM_AT, 8))
                wrong = NULL;
        }
    }
    if (f)
        fclose(f);
    if (wrong) {
        snprintf(reason, STORE_REASON, "%s", wrong);
        free(data);
        return NULL;
    }
    return data;
}

bool saved_write(const char *folder, int place, const SavedHead *h, const uint8_t *data, size_t size) {
    char path[PATH], part[PATH + 8];
    uint8_t head[HEAD];
    memcpy(head, name, sizeof name);
    put(head + VERSION_AT, 4, SAVED_VERSION);
    put(head + HEAD_AT, 4, (uint64_t)h->house);
    put(head + HEAD_AT + 4, 4, (uint64_t)h->opponents);
    put(head + HEAD_AT + 8, 4, (uint64_t)h->side);
    put(head + HEAD_AT + 12, 4, h->seconds);
    put(head + HEAD_AT + 16, 8, (uint64_t)h->when);
    put(head + HEAD_AT + 24, 4, (uint64_t)h->difficulty);
    put(head + HEAD_AT + 28, 4, h->teams);
    put(head + SUM_AT, 8, sum_of(head, data, size));
    path_of(folder, place, path);
    snprintf(part, sizeof part, "%s.new", path);
    make_folder(folder); // it may be there; if it cannot be, the file tells
    FILE *f = fopen(part, "wb");
    if (!f)
        return false;
    bool good = fwrite(head, 1, HEAD, f) == HEAD && fwrite(data, 1, size, f) == size;
    good = !fclose(f) && good;
    good = good && replace(part, path);
    if (!good)
        remove(part);
    return good;
}
