// The saved matches of Enhanced: a few numbered places in a folder, with a file
// for each. Here is what the launcher shows of one, and that it is whole; what is
// in it belongs to enhanced/record.h.
#pragma once
#include "store.h"

enum { SAVED_PLACES = 8, SAVED_TEXT = 96 };
enum { SAVED_VERSION = 12 }; // one more for each change of what is in the files

typedef struct {
    int house, opponents, difficulty, side; // as in Choices (settings.h); difficulty 3: not the same for all
    bool teams;                 // not everybody is alone
    uint32_t seconds;           // played
    int64_t when;               // it was saved, as time() has it
} SavedHead;

// place: from 1 on. A line about it for the player; false when there is no match
// to go on with, and then the line says that.
bool saved_line(const char *folder, int place, char line[SAVED_TEXT]);
bool saved_there(const char *folder, int place); // a file, whatever is in it
// The bytes, to be freed; or NULL, and reason says why in one sentence.
uint8_t *saved_read(const char *folder, int place, size_t *size, char reason[STORE_REASON]);
// Makes the folder. The file that was there stays until the new one is whole.
bool saved_write(const char *folder, int place, const SavedHead *head, const uint8_t *data, size_t size);
