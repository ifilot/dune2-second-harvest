// A match as a row of bytes, and back: everything that decides how it goes on,
// so that it goes on as if it had never been away. The same on every system.
// The files around it are in app/saved.h; a change here is a new SAVED_VERSION
// there.
#pragma once
#include "skirmish.h"

// One and the same function writes a thing and reads it, so that both always
// agree: record_number gives back the value it is given and writes it, or gives
// the one it reads.
typedef struct {
    uint8_t *data;
    size_t size, room, at;
    bool reads;
    bool bad; // not a match: it ends too soon, or has what cannot be
} Record;

int64_t record_number(Record *r, int64_t value);
int64_t record_within(Record *r, int64_t value, int64_t least, int64_t most);
// Reads into an empty one. False, and it stays empty, when that is not possible.
bool record_skirmish(Record *r, Skirmish *s);
void record_results(Record *r, Results *s);
