#include "store.h"
#include "rules.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

// The archives of the game in English, by SHA-256: v1.0, and v1.07 where it
// differs. Hashes only; none of their bytes is in this program.
static const struct {
    const char *name, *digest[FILE_SETS];
} archives[] = {
    {"ATRE.PAK",
     {"c1aafc875fb03de63372de2c8dae2c807cc494f3ec11db166e69dc937a342c80",
      NULL}},
    {"DUNE.PAK",
     {"aa70446f4bc4f82675bc94a5f2706140c641d9e14afbcf7ad2a16b63746dc5c4",
      "a310947048e6ecd115ab323efd15916da6463904d1b1c067d9942eb597e82697"}},
    {"ENGLISH.PAK",
     {"2a95e96c8302afdead2884b5822014f266ce2aac495f821bb08eaccf2f5fc0df",
      "a22e19b861b3aafd855a782d63736842a4768a2406fd14d014e485ff2e52fb22"}},
    {"FINALE.PAK",
     {"c055be8d06df1a3477cf22f1459d11a9ce1c7d597ad079f65e19f9a76add8186",
      "a2c7a08a88ce5160420edb5efaa02fcea0e67acaed1f9f50230306e16495e879"}},
    {"HARK.PAK",
     {"3334ce3f083c850860189c399a19005c67a0924afa9629f5714f3bd15ca6f993",
      NULL}},
    {"INTRO.PAK",
     {"3a4643f583ebc33dacbd2092d53beacb5ec71525115d702c86463c691763d768",
      "6289dea784e2f49f0c50008f52424f87667ec7f160245b69dd4be7be75682c81"}},
    {"INTROVOC.PAK",
     {"272c8060265cf0ddfdf44fcead999caa393864b05a8476f7c1f75e270abc148c",
      NULL}},
    {"MENTAT.PAK",
     {"750356ff40f92d07ceceb0b355b0405791d02c0889c0bef33727cb519b0f200b",
      "3553b6210aab1502bf9a189a9d8fdae2c076ce9c39bc5998c3843316871b635e"}},
    {"MERC.PAK",
     {"772642c12a97d536689bc77e07c9fd1dca7c0ee33877ab59fdee9cabedd3ea0a",
      NULL}},
    {"ORDOS.PAK",
     {"f8f947648409ad8065796394c2a90b7e242862a372aadd7c30dbc7ec88306814",
      NULL}},
    {"SCENARIO.PAK",
     {"937027b2e6195465dda36d0b3da6fd3e06e60ec178bfd4c68b3aa066cd8ffa5f",
      "948469aa556da82f59b48c0d032787c973d7062acf6ed028ba4b789b9b237821"}},
    {"SOUND.PAK",
     {"7f86259630dbdfc07f81dba4986723dc9a00545b1ddbf5b2c14242ebf6f692be",
      NULL}},
    {"VOC.PAK",
     {"7d1abc99efba007017e163a306a1e11df9a41a4cc45e1c6dfa099d81636575ea",
      NULL}},
};
enum {
    ARCHIVES = sizeof archives / sizeof *archives,
    FILES = 256,
    LARGEST = 4 << 20, // the largest archive has 1310138 bytes
};

typedef struct {
    int count;
    StoreFile files[FILES];
    char names[FILES][13];
    uint8_t *blocks[FILES]; // to free
    int block_count;
    bool patched; // made from another set
} Set;
static Set *sets[FILE_SETS];
static char missing[FILE_SETS][STORE_REASON];

const char *store_set_name(FileSet set) {
    return set == FILES_V100 ? "v1.0" : set == FILES_V107 ? "v1.07" : "v1.07+";
}

// ---- SHA-256, FIPS 180-4 ----

static uint32_t turn(uint32_t x, int n) { return x >> n | x << (32 - n); }

static void sha_block(uint32_t h[8], const uint8_t *p) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4,
        0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe,
        0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f,
        0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
        0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc,
        0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
        0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116,
        0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7,
        0xc67178f2};
    uint32_t w[64], s[8];
    for (int i = 0; i < 16; i++, p += 4)
        w[i] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    for (int i = 16; i < 64; i++)
        w[i] = w[i - 16] + w[i - 7] + (turn(w[i - 15], 7) ^ turn(w[i - 15], 18) ^ w[i - 15] >> 3) +
               (turn(w[i - 2], 17) ^ turn(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(s, h, sizeof s);
    for (int i = 0; i < 64; i++) {
        uint32_t a = s[7] + (turn(s[4], 6) ^ turn(s[4], 11) ^ turn(s[4], 25)) +
                     ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
        uint32_t b = (turn(s[0], 2) ^ turn(s[0], 13) ^ turn(s[0], 22)) +
                     ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        memmove(s + 1, s, 7 * sizeof *s);
        s[4] += a;
        s[0] = a + b;
    }
    for (int i = 0; i < 8; i++)
        h[i] += s[i];
}

void store_sha256(const uint8_t *data, size_t size, uint8_t digest[32]) {
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                     0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint8_t last[128] = {0};
    size_t whole = size / 64 * 64, rest = size - whole, end = rest < 56 ? 64 : 128;
    for (size_t i = 0; i < whole; i += 64)
        sha_block(h, data + i);
    if (rest)
        memcpy(last, data + whole, rest);
    last[rest] = 0x80;
    for (int i = 0; i < 8; i++)
        last[end - 1 - i] = (uint8_t)((uint64_t)size * 8 >> 8 * i);
    for (size_t i = 0; i < end; i += 64)
        sha_block(h, last + i);
    for (int i = 0; i < 32; i++)
        digest[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i % 4)));
}

static bool has_digest(const uint8_t *data, size_t size, const char *wanted) {
    uint8_t digest[32];
    char text[65];
    store_sha256(data, size, digest);
    for (int i = 0; i < 32; i++)
        snprintf(text + 2 * i, 3, "%02x", digest[i]);
    return !strcmp(text, wanted);
}

// ---- Sets ----

static bool same_name(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        char x = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, y = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
        if (x != y)
            return false;
    }
    return *a == *b;
}

static void free_set(Set *set) {
    if (!set)
        return;
    for (int i = 0; i < set->block_count; i++)
        free(set->blocks[i]);
    free(set);
}

static bool add(Set *set, const char *name, const uint8_t *data, uint32_t size) {
    if (set->count == FILES || strlen(name) > 12)
        return false;
    char *own = set->names[set->count];
    for (int i = 0; i < 13; i++) {
        own[i] = name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i];
        if (!name[i])
            break;
    }
    set->files[set->count++] = (StoreFile){own, data, size};
    return true;
}

static const StoreFile *find(const StoreFile *files, int count, const char *name) {
    for (int i = 0; i < count; i++)
        if (same_name(files[i].name, name))
            return files + i;
    return NULL;
}

// What the program asks of its folder and the player's cannot answer rightly:
// DUNE2.EXE, of which only the name is looked for (game/startup.c; its overlay
// manager is not in the port), and DUNE.CFG, in which SETUP wrote what the DOS
// machine had. This one says VGA, the FM chip and the digital voice of a Sound
// Blaster, a mouse and extended memory, encoded as engine/files/config.c does.
static bool add_machine(Set *set) {
    static uint8_t config[10];
    static const uint8_t plain[8] = {12, 1, 1, 1, 1, 1, 0, 0};
    uint8_t sum = 0;
    for (int i = 0; i < 8; i++) {
        sum += plain[i];
        config[i] = (uint8_t)(plain[i] + 7 - i) ^ 0xa5;
    }
    config[9] = sum ^ 0xa5;
    return add(set, "DUNE2.EXE", config, 0) && add(set, "DUNE.CFG", config, sizeof config);
}

const StoreFile *store_files(FileSet set, int *count) {
    *count = sets[set] ? sets[set]->count : 0;
    return sets[set] ? sets[set]->files : NULL;
}

const StoreFile *store_file(FileSet set, const char *name) {
    return sets[set] ? find(sets[set]->files, sets[set]->count, name) : NULL;
}

const char *store_missing(FileSet set) {
    return sets[set] ? "" : *missing[set] ? missing[set] : "No game folder is linked yet.";
}

bool store_patched(FileSet set) { return sets[set] && sets[set]->patched; }

void store_clear(void) {
    for (int i = 0; i < FILE_SETS; i++) {
        free_set(sets[i]);
        sets[i] = NULL;
        *missing[i] = 0;
    }
}

// ---- Patches ----

typedef struct {
    const uint8_t *at, *end;
    bool bad;
} Reader;

static const uint8_t *take(Reader *r, size_t n) {
    static const uint8_t none[64];
    if (r->bad || n > (size_t)(r->end - r->at)) {
        r->bad = true;
        return none;
    }
    r->at += n;
    return r->at - n;
}

static uint64_t number(Reader *r) {
    uint64_t value = 0;
    for (int shift = 0; shift < 63; shift += 7) {
        uint8_t byte = *take(r, 1);
        value |= (uint64_t)(byte & 127) << shift;
        if (byte < 128)
            return value;
    }
    r->bad = true;
    return 0;
}

static int64_t signed_number(Reader *r) {
    uint64_t v = number(r);
    return v & 1 ? -(int64_t)(v / 2) - 1 : (int64_t)(v / 2);
}

static uint32_t word(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

enum { ENTRY = 13 + 4 + 32 }; // name, size, digest

static bool matches(const uint8_t *entry, const uint8_t *data, size_t size) {
    uint8_t digest[32];
    if (size != word(entry + 13))
        return false;
    store_sha256(data, size, digest);
    return !memcmp(digest, entry + 17, 32);
}

// The commands. Every place and length comes from the patch and is checked.
static bool obey(Reader *r, uint8_t *data, size_t made, size_t size) {
    int64_t place = 0;
    for (;;) {
        uint8_t kind = *take(r, 1);
        if (!kind || r->bad)
            return !r->bad && made == size;
        uint64_t n = number(r);
        if (n > size - made || (kind == 3 && n > (size - made) / 4))
            return false;
        if (kind == 1) {
            memcpy(data + made, take(r, n), r->bad ? 0 : n);
            place += n;
            made += n;
            continue;
        }
        int64_t step = signed_number(r);
        if (kind > 3 || r->bad || step > (int64_t)size || step < -(int64_t)size)
            return false;
        place += step;
        if (place < 0 || place >= (int64_t)made)
            return false;
        if (kind == 2) {
            // Forward and byte by byte: the source may run into what is made.
            for (uint64_t i = 0; i < n; i++)
                data[made++] = data[place++];
            continue;
        }
        uint32_t more = (uint32_t)signed_number(r);
        for (uint64_t i = 0; i < n; i++, place += 4) {
            if (place + 4 > (int64_t)made)
                return false;
            uint32_t v = word(data + place) + more;
            for (int b = 0; b < 4; b++)
                data[made++] = (uint8_t)(v >> 8 * b);
        }
    }
}

// Fills made with count new files, whose bytes the caller frees with *block.
static bool apply(const StorePatch *patch, const StoreFile *files, int file_count, StoreFile *made,
                  int *count, uint8_t **block, char *reason) {
    Reader r = {patch->data, patch->data + patch->size, false};
    snprintf(reason, STORE_REASON, "The built-in patch %s is damaged.", patch->name);
    if (memcmp(take(&r, 5), "D2SP\1", 5))
        return false;
    int old = *take(&r, 1);
    const uint8_t *from = r.at;
    for (int i = 0; i < old; i++)
        take(&r, ENTRY);
    *count = *take(&r, 1);
    const uint8_t *to = r.at;
    for (int i = 0; i < *count; i++)
        take(&r, ENTRY);
    if (r.bad || *count > ARCHIVES)
        return false;
    size_t size = 0, at = 0;
    for (const uint8_t *e = from; e < from + old * ENTRY; e += ENTRY)
        size += word(e + 13);
    size_t start = size;
    for (int i = 0; i < *count; i++)
        size += word(to + i * ENTRY + 13);
    if (size > 2u * ARCHIVES * LARGEST)
        return false;
    uint8_t *data = malloc(size + 1);
    if (!data) {
        snprintf(reason, STORE_REASON, "There is not enough memory.");
        return false;
    }
    for (int i = 0; i < old; i++) {
        const uint8_t *entry = from + i * ENTRY;
        char name[14] = {0};
        memcpy(name, entry, 13);
        const StoreFile *file = find(files, file_count, name);
        if (!file || !matches(entry, file->data, file->size)) {
            snprintf(reason, STORE_REASON, "%s is not the file that the patch %s is for.", name,
                     patch->name);
            free(data);
            return false;
        }
        memcpy(data + at, file->data, file->size);
        at += file->size;
    }
    bool good = obey(&r, data, start, size);
    at = start;
    for (int i = 0; good && i < *count; i++) {
        const uint8_t *entry = to + i * ENTRY;
        uint32_t length = word(entry + 13);
        good = !entry[12] && matches(entry, data + at, length);
        made[i] = (StoreFile){(const char *)entry, data + at, length};
        at += length;
    }
    if (!good) {
        free(data);
        return false;
    }
    *block = data;
    return true;
}

// A set as if the player had run the official patch on the folder of from.
static Set *patched(const StorePatch *patch, const Set *from, char *reason) {
    StoreFile made[ARCHIVES];
    int count;
    Set *set = calloc(1, sizeof *set);
    if (!set || !apply(patch, from->files, from->count, made, &count, set->blocks, reason)) {
        free(set);
        return NULL;
    }
    set->block_count = 1;
    set->patched = true;
    for (int i = 0; i < count; i++)
        add(set, made[i].name, made[i].data, made[i].size);
    for (int i = 0; i < from->count; i++)
        if (!find(set->files, count, from->files[i].name))
            add(set, from->files[i].name, from->files[i].data, from->files[i].size);
    for (int i = 0; i < ARCHIVES; i++) {
        const char *wanted = archives[i].digest[patch->to] ? archives[i].digest[patch->to]
                                                           : archives[i].digest[FILES_V100];
        const StoreFile *file = find(set->files, set->count, archives[i].name);
        if (!file || !has_digest(file->data, file->size, wanted)) {
            snprintf(reason, STORE_REASON, "The built-in patch %s does not give %s of %s.",
                     patch->name, archives[i].name, store_set_name(patch->to));
            free_set(set);
            return NULL;
        }
    }
    return set;
}

bool store_patch(const StorePatch *patch, char reason[STORE_REASON]) {
    if (!sets[patch->from] || sets[patch->from]->patched) {
        snprintf(reason, STORE_REASON, "The patch %s needs the files of %s.", patch->name,
                 store_set_name(patch->from));
        return false;
    }
    Set *set = patched(patch, sets[patch->from], reason);
    if (!set)
        return false;
    free_set(sets[patch->to]);
    sets[patch->to] = set;
    if (patch->to == FILES_V107) { // made from the set that has just gone
        free_set(sets[FILES_V107_PLUS]);
        sets[FILES_V107_PLUS] = NULL;
    }
    return true;
}

// The files of 1.0.7+: those of v1.07, with the archives that the rules
// change made anew.
static void corrected(const Set *from) {
    char *reason = missing[FILES_V107_PLUS];
    Set *set = calloc(1, sizeof *set);
    bool good = set != NULL;
    for (int i = 0; good && i < from->count; i++) {
        const StoreFile *file = from->files + i;
        uint32_t size;
        uint8_t *data = rules_apply(file->name, file->data, file->size, &size, reason, STORE_REASON);
        if (data) {
            set->blocks[set->block_count++] = data;
            good = add(set, file->name, data, size);
        } else
            good = !*reason && add(set, file->name, file->data, file->size);
    }
    if (!good) {
        if (!*reason)
            snprintf(reason, STORE_REASON, "There is not enough memory.");
        free_set(set);
        return;
    }
    set->patched = true;
    sets[FILES_V107_PLUS] = set;
}

// ---- The player's folder ----

static uint8_t *read_file(const char *path, uint32_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    uint8_t *data = NULL;
    long length = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (length >= 0 && length <= LARGEST && !fseek(f, 0, SEEK_SET) && (data = malloc(length + 1)) &&
        fread(data, 1, length, f) != (size_t)length) {
        free(data);
        data = NULL;
    }
    fclose(f);
    *size = (uint32_t)length;
    return data;
}

// The folder that a line of text means: blanks and quotes around it go, and
// of a file its folder is taken.
static bool folder_of(const char *path, char folder[STORE_PATH]) {
    struct stat status;
    size_t length;
    while (*path == ' ' || *path == '\t' || *path == '"' || *path == '\'')
        path++;
    length = strlen(path);
    while (length && strchr(" \t\r\n\"'", path[length - 1]))
        length--;
    if (!length || length >= STORE_PATH)
        return false;
    memcpy(folder, path, length);
    folder[length] = 0;
    while (length > 1 && (folder[length - 1] == '/' || folder[length - 1] == '\\') &&
           folder[length - 2] != ':')
        folder[--length] = 0;
    if (stat(folder, &status))
        return false;
    if (S_ISDIR(status.st_mode))
        return true;
    char *slash = strrchr(folder, '/');
#ifdef _WIN32
    char *back = strrchr(folder, '\\');
    if (back && (!slash || back > slash))
        slash = back;
#endif
    if (slash)
        slash[slash == folder] = 0;
    else
        strcpy(folder, ".");
    return true;
}

static Set *read_folder(const char *folder, char *reason) {
    bool present[ARCHIVES] = {false};
    struct dirent *entry;
    DIR *dir = opendir(folder);
    if (!dir) {
        snprintf(reason, STORE_REASON, "The folder cannot be read.");
        return NULL;
    }
    // First the names: do not read a folder that is something else.
    int here = 0;
    while ((entry = readdir(dir)))
        for (int i = 0; i < ARCHIVES; i++)
            if (!present[i] && same_name(entry->d_name, archives[i].name)) {
                present[i] = true;
                here++;
            }
    if (here < ARCHIVES) {
        const char *absent = "";
        for (int i = ARCHIVES - 1; i >= 0; i--)
            if (!present[i])
                absent = archives[i].name;
        if (!here)
            snprintf(reason, STORE_REASON,
                     "This is not a folder of Dune II: it has none of its files (%s and others).",
                     absent);
        else
            snprintf(reason, STORE_REASON, "The game is not complete there: %s is missing%s.",
                     absent, ARCHIVES - here > 1 ? ", and more" : "");
        closedir(dir);
        return NULL;
    }
    Set *set = calloc(1, sizeof *set);
    // Room is kept for the archives: a folder full of other files loses some
    // of those, not one of the game's.
    int loose = 0;
    rewinddir(dir);
    while (set && (entry = readdir(dir))) {
        char path[2 * STORE_PATH];
        struct stat status;
        uint32_t size;
        const char *name = entry->d_name, *dot = strrchr(name, '.');
        // The program's own and those of add_machine, and names DOS has not.
        if (strlen(name) > 12 || (dot && same_name(dot, ".EXE")) || same_name(name, "DUNE.CFG") ||
            find(set->files, set->count, name))
            continue;
        bool archive = false;
        for (int i = 0; i < ARCHIVES; i++)
            archive |= same_name(name, archives[i].name);
        if (!archive && loose >= FILES - 2 - ARCHIVES)
            continue;
        snprintf(path, sizeof path, "%s/%s", folder, name);
        if (stat(path, &status) || !S_ISREG(status.st_mode) || status.st_size > LARGEST)
            continue;
        uint8_t *data = read_file(path, &size);
        if (!data) {
            snprintf(reason, STORE_REASON, "%.12s cannot be read.", name);
            free_set(set);
            set = NULL;
            break;
        }
        set->blocks[set->block_count++] = data;
        add(set, name, data, size);
        loose += !archive;
    }
    closedir(dir);
    if (set)
        add_machine(set);
    return set;
}

// The version that the archives are of, or -1.
static int recognise(const Set *set, char *reason) {
    const char *strange = NULL, *first[FILE_SETS] = {NULL};
    int votes[FILE_SETS] = {0};
    for (int i = 0; i < ARCHIVES; i++) {
        const StoreFile *file = find(set->files, set->count, archives[i].name);
        bool old = file && has_digest(file->data, file->size, archives[i].digest[FILES_V100]);
        if (!archives[i].digest[FILES_V107]) {
            if (!old)
                strange = archives[i].name;
        } else if (old) {
            votes[FILES_V100]++;
            first[FILES_V100] = archives[i].name;
        } else if (file && has_digest(file->data, file->size, archives[i].digest[FILES_V107])) {
            votes[FILES_V107]++;
            first[FILES_V107] = archives[i].name;
        } else
            strange = archives[i].name;
    }
    if (strange)
        snprintf(reason, STORE_REASON,
                 "%s is not the one of the English v1.0 or v1.07: another edition, or changed.",
                 strange);
    else if (votes[FILES_V100] && votes[FILES_V107])
        snprintf(reason, STORE_REASON, "The versions are mixed: %s is of v1.0, %s of v1.07.",
                 first[FILES_V100], first[FILES_V107]);
    else
        return votes[FILES_V100] ? FILES_V100 : FILES_V107;
    return -1;
}

int store_link(const char *path, char folder[STORE_PATH], char reason[STORE_REASON]) {
    char place[STORE_PATH];
    *reason = 0;
    if (!folder_of(path, place)) {
        snprintf(reason, STORE_REASON, "There is no such folder.");
        return -1;
    }
    Set *set = read_folder(place, reason);
    if (!set) {
        if (!*reason)
            snprintf(reason, STORE_REASON, "There is not enough memory.");
        return -1;
    }
    int version = recognise(set, reason);
    if (version < 0) {
        free_set(set);
        return -1;
    }
    // A set made from the old one shares its loose files.
    for (int i = 0; i < FILE_SETS; i++)
        if (i == version || (sets[i] && sets[i]->patched)) {
            free_set(sets[i]);
            sets[i] = NULL;
            *missing[i] = 0;
        }
    sets[version] = set;
    for (int i = 0; i < FILE_SETS; i++)
        if (!sets[i])
            snprintf(missing[i], STORE_REASON, "This needs the files of %s.",
                     store_set_name(i == FILES_V107_PLUS ? FILES_V107 : i));
    for (int i = 0; i < store_patch_count; i++) {
        const StorePatch *patch = store_patches + i;
        if (sets[patch->from] && !sets[patch->from]->patched && !sets[patch->to])
            store_patch(patch, missing[patch->to]);
    }
    if (sets[FILES_V107] && !sets[FILES_V107_PLUS])
        corrected(sets[FILES_V107]);
    memcpy(folder, place, sizeof place);
    return version;
}
