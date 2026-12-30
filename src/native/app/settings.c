#define _XOPEN_SOURCE 700
#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

Choices choices = {"", -1, -1};
// In use, and as remembered: --game does not change the second.
static char folders[FILE_SETS][STORE_PATH], kept[FILE_SETS][STORE_PATH], file[STORE_PATH];

bool beside(const char *executable, const char *name, char path[STORE_PATH]) {
#ifdef _WIN32
    // In UTF-8, as app/dune2.manifest asks for.
    (void)executable;
    DWORD length = GetModuleFileNameA(NULL, path, STORE_PATH);
    if (!length || length >= STORE_PATH)
        return false;
    char *slash = strrchr(path, '\\');
#else
    ssize_t length = readlink("/proc/self/exe", path, STORE_PATH - 1);
    if (length > 0)
        path[length] = 0;
    else if (strlen(executable) < STORE_PATH)
        strcpy(path, executable);
    else
        return false;
    char *slash = strrchr(path, '/');
#endif
    size_t dir = slash ? (size_t)(slash - path) + 1 : 0;
    if (dir + strlen(name) >= STORE_PATH)
        return false;
    strcpy(path + dir, name);
    return true;
}

// The value in a line "name = value", or NULL.
static const char *value_of(const char *line, const char *name) {
    size_t n = strlen(name);
    if (strncmp(line, name, n))
        return NULL;
    line += n + strspn(line + n, " ");
    return *line == '=' ? line + 1 + strspn(line + 1, " ") : NULL;
}

static void choice(const char *line) {
    static const char *const names[] = {"questions", "full screen"};
    int *switches[] = {&choices.questions, &choices.full_screen};
    const char *value = value_of(line, "engine");
    if (value)
        snprintf(choices.engine, sizeof choices.engine, "%s", value);
    for (int i = 0; i < 2; i++)
        if ((value = value_of(line, names[i])))
            *switches[i] = !strcmp(value, "on") ? 1 : !strcmp(value, "off") ? 0 : -1;
}

const char *settings_folder(FileSet set) { return folders[set]; }

static int link_one(const char *path, char reason[STORE_REASON]) {
    char folder[STORE_PATH];
    int set = store_link(path, folder, reason);
    if (set >= 0)
        strcpy(folders[set], folder);
    return set;
}

bool settings_read(const char *executable, char reason[STORE_REASON]) {
    char line[STORE_PATH + 32];
    bool good = true, any = false;
    *reason = 0;
    if (!beside(executable, "second-harvest.cfg", file)) {
        *file = 0;
        return false;
    }
    FILE *f = fopen(file, "r");
    if (!f)
        return false;
    while (fgets(line, sizeof line, f)) {
        const char *value = NULL;
        line[strcspn(line, "\r\n")] = 0;
        choice(line);
        int set = 0;
        while (set <= FILES_V107 && !(value = value_of(line, store_set_name(set))))
            set++;
        if (!value || !*value || strlen(value) >= STORE_PATH)
            continue;
        any = true;
        strcpy(folders[set], value);
        strcpy(kept[set], value);
        char why[STORE_REASON];
        if (link_one(value, why) < 0) {
            snprintf(reason, STORE_REASON, "%.90s: %.150s", value, why);
            good = false;
        }
    }
    fclose(f);
    return any && good;
}

void absolute(char path[STORE_PATH]) {
#ifdef _WIN32
    char full[STORE_PATH];
    DWORD length = GetFullPathNameA(path, STORE_PATH, full, NULL);
    if (length && length < STORE_PATH)
        strcpy(path, full);
#else
    char *full = realpath(path, NULL);
    if (full && strlen(full) < STORE_PATH)
        strcpy(path, full);
    free(full);
#endif
}

bool settings_save(void) {
    FILE *f = *file ? fopen(file, "w") : NULL;
    if (!f)
        return false;
    for (int i = 0; i < FILE_SETS; i++)
        if (*kept[i])
            fprintf(f, "%s = %s\n", store_set_name(i), kept[i]);
    if (*choices.engine)
        fprintf(f, "engine = %s\n", choices.engine);
    if (choices.questions >= 0)
        fprintf(f, "questions = %s\n", choices.questions ? "on" : "off");
    if (choices.full_screen >= 0)
        fprintf(f, "full screen = %s\n", choices.full_screen ? "on" : "off");
    bool good = !ferror(f);
    return !fclose(f) && good;
}

bool settings_link(const char *path, bool keep, char reason[STORE_REASON]) {
    int set = link_one(path, reason);
    if (set < 0)
        return false;
    if (!keep)
        return true;
    absolute(folders[set]); // the next start can be from elsewhere
    strcpy(kept[set], folders[set]);
    if (!settings_save())
        snprintf(reason, STORE_REASON,
                 "The folder is linked, but second-harvest.cfg beside the program cannot be "
                 "written: you will be asked again.");
    return true;
}
