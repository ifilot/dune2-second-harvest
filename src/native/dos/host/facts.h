/* What facts.c tells script.c about the running game. */
#ifndef DOS_HOST_FACTS_H
#define DOS_HOST_FACTS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool (*value)(const char *name, int32_t *value); /* false: no such fact */
    void (*line)(char *out, int room);
    bool (*answer)(char *out); /* to the manual's question; 1000 characters */
    bool (*unit)(int type, int *x, int *y); /* where it is on the screen */
    uint64_t (*state)(void); /* a sum of the state of the game: facts.c */
} HostFacts;
extern const HostFacts *host_facts; /* script.c; null without facts.c */

#endif
