// The asset store by itself, for tests/native/store_check.py:
//   store_checks link FOLDER...   links them behind each other
//   store_checks damage FOLDER    the patch that starts at the folder's version
//                                 with a byte changed, for each byte seventh of
//                                 its head and 60 others
//   store_checks sha FILE
#include "app/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_digest(const uint8_t *data, size_t size, const char *name) {
    uint8_t digest[32];
    store_sha256(data, size, digest);
    for (int i = 0; i < 32; i++)
        printf("%02x", digest[i]);
    printf("  %s\n", name);
}

static int damage(int version) {
    int refused = 0, tried = 0;
    char reason[STORE_REASON];
    int which = 0;
    while (which < store_patch_count && (int)store_patches[which].from != version)
        which++;
    if (which == store_patch_count)
        return 1;
    StorePatch patch = store_patches[which];
    if (!store_patch(&patch, reason))
        return 1;
    uint8_t *data = malloc(patch.size);
    size_t step = patch.size / 60;
    for (size_t at = 0; at < patch.size; at += at < 640 ? 7 : step) {
        memcpy(data, patch.data, patch.size);
        data[at] ^= 0x55; // not 0x20: small letters in a name mean the same
        patch.data = data;
        tried++;
        if (!store_patch(&patch, reason))
            refused++;
        else
            printf("byte %zu accepted\n", at);
        patch.data = store_patches[which].data;
    }
    for (size_t size = 0; size < patch.size; size += 4001) { // cut short
        StorePatch cut = {patch.name, data, size, patch.from, patch.to};
        memcpy(data, patch.data, size);
        tried++;
        if (!store_patch(&cut, reason))
            refused++;
    }
    free(data);
    printf("%d of %d damaged patches refused\n", refused, tried);
    return refused != tried;
}

int main(int argc, char **argv) {
    char folder[STORE_PATH], reason[STORE_REASON];
    if (argc < 3)
        return 2;
    if (!strcmp(argv[1], "sha")) {
        FILE *f = fopen(argv[2], "rb");
        static uint8_t data[1 << 20];
        if (!f)
            return 2;
        print_digest(data, fread(data, 1, sizeof data, f), "-");
        fclose(f);
        return 0;
    }
    int version = -1;
    for (int i = 2; i < argc; i++)
        if ((version = store_link(argv[i], folder, reason)) >= 0)
            printf("linked %s\n", folder);
        else
            printf("refused %s\n", reason);
    if (!strcmp(argv[1], "damage"))
        return damage(version);
    for (int set = 0; set < FILE_SETS; set++) {
        int count;
        const StoreFile *files = store_files(set, &count);
        printf("%s: %d files%s%s%s\n", store_set_name(set), count, store_patched(set) ? ", made" : "",
               *store_missing(set) ? ", " : "", store_missing(set));
        for (int i = 0; i < count; i++)
            print_digest(files[i].data, files[i].size, files[i].name);
    }
    store_clear();
    return 0;
}
