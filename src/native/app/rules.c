// See rules.h. The same as tools/dune2_classic107plus.py does, which
// tests/native/dos/classic107plus_check.py compares byte for byte.
#include "rules.h"
#include "store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "classic107plus.inc" // rules[]

enum { MEMBERS = 256, NAME = 16 };

typedef struct {
    char name[NAME];
    uint8_t *data;
    size_t size;
} Member;

static uint32_t get32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> 8 * i);
}

// The members of an archive, each in a block of its own.
static int split(const uint8_t *pak, size_t size, Member *members) {
    int count = 0;
    size_t at = 0;
    uint32_t start[MEMBERS], first = 0;
    for (;;) {
        if (at + 4 > size)
            return -1;
        uint32_t offset = get32(pak + at);
        at += 4;
        if (!offset)
            break;
        const uint8_t *end = memchr(pak + at, 0, size - at);
        if (!end || count == MEMBERS || end - (pak + at) >= NAME || offset > size ||
            (count && offset < start[count - 1]))
            return -1;
        strcpy(members[count].name, (const char *)pak + at);
        start[count] = offset;
        if (!count)
            first = offset;
        count++;
        at = (size_t)(end - pak) + 1;
    }
    if (!count || at != first)
        return -1;
    for (int i = 0; i < count; i++) {
        size_t length = (i + 1 < count ? start[i + 1] : size) - start[i];
        members[i].size = length;
        if (!(members[i].data = malloc(length + 1)))
            return -1;
        memcpy(members[i].data, pak + start[i], length);
    }
    return count;
}

static uint8_t *join(const Member *members, int count, uint32_t *made) {
    size_t head = 4, body = 0;
    for (int i = 0; i < count; i++) {
        head += 4 + strlen(members[i].name) + 1;
        body += members[i].size;
    }
    uint8_t *pak = malloc(head + body), *at = pak;
    if (!pak)
        return NULL;
    size_t offset = head;
    for (int i = 0; i < count; i++) {
        put32(at, (uint32_t)offset);
        strcpy((char *)at + 4, members[i].name);
        at += 4 + strlen(members[i].name) + 1;
        memcpy(pak + offset, members[i].data, members[i].size);
        offset += members[i].size;
    }
    put32(at, 0);
    *made = (uint32_t)(head + body);
    return pak;
}

static size_t occurrences(const uint8_t *data, size_t size, const char *find) {
    size_t n = strlen(find), found = 0;
    for (size_t i = 0; n && i + n <= size;)
        if (!memcmp(data + i, find, n)) {
            found++;
            i += n;
        } else
            i++;
    return found;
}

// data[0..size) with every find replaced by write, appended at out.
static size_t replaced(uint8_t *out, const uint8_t *data, size_t size, const char *find,
                       const char *write) {
    size_t n = strlen(find), w = strlen(write), made = 0;
    for (size_t i = 0; i < size;)
        if (n && i + n <= size && !memcmp(data + i, find, n)) {
            memcpy(out + made, write, w);
            made += w;
            i += n;
        } else
            out[made++] = data[i++];
    return made;
}

static bool digest_is(const uint8_t *data, size_t size, const uint8_t *wanted) {
    uint8_t digest[32];
    store_sha256(data, size, digest);
    return !memcmp(digest, wanted, 32);
}

// The line at `at`: its end, with its CR LF.
static size_t line_end(const uint8_t *data, size_t size, size_t at) {
    for (size_t i = at; i + 1 < size; i++)
        if (data[i] == '\r' && data[i + 1] == '\n')
            return i + 2;
    return size;
}

static int upper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

static bool is_section(const uint8_t *line, size_t length, const char *name) {
    size_t n = strlen(name);
    if (length < n + 2 || line[0] != '[' || line[n + 1] != ']')
        return false;
    for (size_t i = 0; i < n; i++)
        if (upper(line[i + 1]) != upper(name[i]))
            return false;
    return true;
}

static bool change_section(Member *m, const Rule *rule, const RulePlace *place) {
    size_t at = 0, size = m->size;
    while (at < size && !is_section(m->data + at, line_end(m->data, size, at) - at, rule->section))
        at = line_end(m->data, size, at);
    if (at >= size)
        return false;
    // Room for a longer text at every byte.
    size_t room = size * (rule->write ? strlen(rule->write) + 1 : 1) + 1;
    uint8_t *out = malloc(room), *old = malloc(size + 1);
    size_t made = 0, hit = 0;
    int found = 0;
    bool good = out && old;
    if (good) {
        size_t next = line_end(m->data, size, at);
        memcpy(out, m->data, next);
        made = next;
        for (at = next; at < size && m->data[at] != '['; at = next) {
            next = line_end(m->data, size, at);
            const uint8_t *line = m->data + at;
            size_t length = next - at;
            size_t n = rule->drop ? length >= strlen(rule->drop) &&
                                        !memcmp(line, rule->drop, strlen(rule->drop))
                                  : occurrences(line, length, rule->find);
            if (n) {
                memcpy(old + hit, line, length);
                hit += length;
                found += (int)n;
                if (!rule->drop)
                    made += replaced(out + made, line, length, rule->find, rule->write);
            } else {
                memcpy(out + made, line, length);
                made += length;
            }
        }
        memcpy(out + made, m->data + at, size - at);
        made += size - at;
        good = found == place->count && digest_is(old, hit, place->digest);
    }
    free(old);
    if (!good) {
        free(out);
        return false;
    }
    free(m->data);
    m->data = out;
    m->size = made;
    return true;
}

static bool change_text(Member *m, const Rule *rule, const RulePlace *place) {
    size_t size = m->size, start, count = 0;
    if (rule->string >= 0) {
        if (size < 2)
            return false;
        count = (m->data[0] | (size_t)m->data[1] << 8) / 2;
        if ((size_t)rule->string >= count || 2 * count > size)
            return false;
        start = m->data[2 * rule->string] | (size_t)m->data[2 * rule->string + 1] << 8;
    } else
        start = (size_t)rule->at;
    if (!start || start >= size)
        return false;
    const uint8_t *end = memchr(m->data + start, 0, size - start);
    if (!end)
        return false;
    size_t length = (size_t)(end - m->data) - start;
    if ((int)occurrences(m->data + start, length, rule->find) != place->count ||
        !digest_is(m->data + start, length, place->digest))
        return false;
    uint8_t *out = malloc(size + length * strlen(rule->write) + 1);
    if (!out)
        return false;
    memcpy(out, m->data, start);
    size_t now = replaced(out + start, m->data + start, length, rule->find, rule->write);
    memcpy(out + start + now, end, size - start - length);
    if (now != length) {
        if (rule->string < 0) {
            free(out);
            return false;
        }
        for (size_t i = 0; i < count; i++) { // the strings behind it have moved
            size_t offset = out[2 * i] | (size_t)out[2 * i + 1] << 8;
            if (offset > start)
                offset = offset + now - length;
            out[2 * i] = (uint8_t)offset;
            out[2 * i + 1] = (uint8_t)(offset >> 8);
        }
    }
    free(m->data);
    m->data = out;
    m->size = size - length + now;
    return true;
}

uint8_t *rules_run(const Rule *table, int count, const char *archive, const uint8_t *data,
                   size_t size, uint32_t *made, char *reason, size_t room) {
    bool any = false;
    for (int i = 0; i < count; i++)
        any |= !strcmp(table[i].archive, archive);
    *reason = 0;
    if (!any)
        return NULL;
    Member *members = calloc(MEMBERS, sizeof *members);
    int n = members ? split(data, size, members) : -1;
    uint8_t *result = NULL;
    if (n < 0)
        snprintf(reason, room, "%s cannot be taken apart.", archive);
    for (int i = 0; n > 0 && i < count && !*reason; i++) {
        const Rule *rule = table + i;
        if (strcmp(rule->archive, archive))
            continue;
        for (int p = 0; p < rule->place_count && !*reason; p++) {
            const RulePlace *place = rule->places + p;
            int k = 0;
            while (k < n && strcmp(members[k].name, place->member))
                k++;
            if (k == n || !(rule->section ? change_section(members + k, rule, place)
                                          : change_text(members + k, rule, place)))
                snprintf(reason, room, "The rule %s does not fit %s.", rule->id, place->member);
        }
    }
    if (n > 0 && !*reason && !(result = join(members, n, made)))
        snprintf(reason, room, "There is not enough memory.");
    for (int i = 0; members && i < MEMBERS; i++)
        free(members[i].data);
    free(members);
    return result;
}

uint8_t *rules_apply(const char *archive, const uint8_t *data, size_t size, uint32_t *made,
                     char *reason, size_t room) {
    return rules_run(rules, (int)(sizeof rules / sizeof *rules), archive, data, size, made, reason,
                     room);
}
