// The corrections of the files that 1.0.7+ has: rules that say what to find
// in a part of a member of an archive and what to put there
// (patches/classic107plus.json; tools/dune2_classic107plus.py describes them
// and makes the table that rules.c holds).
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *member;
    int count;          // occurrences of find, or lines dropped
    uint8_t digest[32]; // of what is replaced
} RulePlace;

typedef struct {
    const char *id, *archive;
    const char *section, *find, *write, *drop; // NULL where not used
    int string, at;                            // -1 where not used
    const RulePlace *places;
    int place_count;
} Rule;

// The archive of that name with its rules applied: a new block that the caller
// frees, with *made its size. NULL: a rule does not fit (or there is no
// memory), and reason says which. An archive without rules is NULL with an
// empty reason.
uint8_t *rules_apply(const char *archive, const uint8_t *data, size_t size, uint32_t *made,
                     char *reason, size_t room);
// The same with a table of the caller's, for the check.
uint8_t *rules_run(const Rule *table, int count, const char *archive, const uint8_t *data,
                   size_t size, uint32_t *made, char *reason, size_t room);
