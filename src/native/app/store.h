// The game's own files, which the player has and the program does not bring.
// They are read once from the folder that the player named, checked, and kept
// in memory by name. Every engine takes them from here.
#pragma once
#include "dos/rtl/dos_rtl.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// FILES_V107_PLUS: the files of 1.0.7+, always made from those of v1.07 by
// rules that are built in (rules.h); never read from a folder.
typedef enum { FILES_V100, FILES_V107, FILES_V107_PLUS, FILE_SETS } FileSet;
typedef struct dos_data_file StoreFile;

enum { STORE_PATH = 4096, STORE_REASON = 256 };

// Take the files of a folder. path may also name a file in it, as when the
// player drops one, and may stand in quotes. A folder of v1.0 or of v1.07 gives
// both sets, the other one by a patch that is built in, and 1.0.7+. Gives the
// version that the folder is of; store_patched tells for each set whether it
// was made. -1 leaves the store as it was, and reason says in one sentence what
// is wrong. folder receives the folder for the settings.
int store_link(const char *path, char folder[STORE_PATH], char reason[STORE_REASON]);
// The files of one version, or NULL. The bytes stay until the end of the
// program or the next link of the same version.
const StoreFile *store_files(FileSet set, int *count);
const StoreFile *store_file(FileSet set, const char *name);
// Why a set is not there. Never NULL.
const char *store_missing(FileSet set);
const char *store_set_name(FileSet set);
bool store_patched(FileSet set); // made from another set, not read from a folder
void store_clear(void);

// Make the files of a set out of another one. A patch names its files by size
// and SHA-256 at both ends, so it can join any two sets
// (tools/dune2_store_patch.py describes the format).
typedef struct {
    const char *name; // of the patch
    const uint8_t *data;
    size_t size;
    FileSet from, to;
} StorePatch;
extern const StorePatch store_patches[];
extern const int store_patch_count;
// Fills the set it leads to, when the one it starts from is there and every
// archive then is as it should be. store_link does this with those built in.
bool store_patch(const StorePatch *patch, char reason[STORE_REASON]);
void store_sha256(const uint8_t *data, size_t size, uint8_t digest[32]);
