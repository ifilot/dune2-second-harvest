#include "title.h"
#include <string.h>

// A file in an archive: the names stand at its beginning, each behind the
// place of its bytes, and end with the place 0.
static const uint8_t *entry(const StoreFile *pak, const char *name, size_t *size) {
    const uint8_t *d = pak->data, *found = NULL;
    size_t length = pak->size, at = 0;
    while (at + 4 < length) {
        size_t place = d[at] | d[at + 1] << 8 | d[at + 2] << 16 | (size_t)d[at + 3] << 24;
        if (found) {
            *size = (place && place <= length ? place : length) - (size_t)(found - d);
            return *size <= length ? found : NULL;
        }
        const uint8_t *end = memchr(d + at + 4, 0, length - at - 4);
        if (!place || place >= length || !end)
            return NULL;
        if (!strcmp((const char *)d + at + 4, name))
            found = d + place;
        at = (size_t)(end - d) + 1;
    }
    return NULL;
}

// Westwood's packing of a picture: copies of what is there already, runs of
// one value, and plain bytes. True when out is full at the end.
static bool unpack(const uint8_t *in, size_t size, uint8_t *out, size_t room) {
    size_t at = 0, made = 0;
    while (at < size) {
        unsigned code = in[at++];
        size_t count, from;
        if (code == 0x80)
            return made == room;
        // The bytes that belong to the code.
        if (size - at < (code < 0x80    ? 1u
                         : code == 0xfe ? 3u
                         : code == 0xff ? 4u
                                        : 2u) &&
            (code < 0x80 || code >= 0xc0))
            return false;
        if (code < 0x80) {
            count = (code >> 4) + 3;
            size_t back = (code & 15) << 8 | in[at++];
            if (!back || back > made)
                return false;
            from = made - back;
        } else if (code < 0xc0) {
            count = code & 63;
            if (count > size - at || count > room - made)
                return false;
            memcpy(out + made, in + at, count);
            at += count;
            made += count;
            continue;
        } else if (code == 0xfe) {
            count = in[at] | in[at + 1] << 8;
            if (count > room - made)
                return false;
            memset(out + made, in[at + 2], count);
            at += 3;
            made += count;
            continue;
        } else {
            count = (code & 63) + 3;
            if (code == 0xff) {
                count = in[at] | in[at + 1] << 8;
                at += 2;
            }
            from = in[at] | in[at + 1] << 8;
            at += 2;
        }
        if (count > room - made || from >= made)
            return false;
        while (count--)
            out[made++] = out[from++];
    }
    return false;
}

bool title_read(const StoreFile *intro, Title *t) {
    enum { WIDTH = 320, HEIGHT = 200, HEAD = 10 };
    size_t size = 0, colors = 0;
    memset(t, 0, sizeof *t);
    const uint8_t *cps = intro ? entry(intro, "TITLE.CPS", &size) : NULL;
    const uint8_t *pal = intro ? entry(intro, "INTRO.PAL", &colors) : NULL;
    // Its head: the size, the packing (4), the size unpacked and the size of
    // colours of its own, of which it has none.
    if (!cps || !pal || colors != 768 || size < HEAD || cps[2] != 4 || cps[8] || cps[9] ||
        !unpack(cps + HEAD, size - HEAD, t->pixels, WIDTH * HEIGHT))
        return false;
    // From the first row with anything in it to the last of the rule, which is
    // as good as as wide as the picture.
    int top = -1, bottom = -1;
    for (int y = 0; y < HEIGHT; y++) {
        int count = 0;
        for (int x = 0; x < WIDTH; x++)
            count += t->pixels[y * WIDTH + x] != 0;
        if (count && top < 0)
            top = y;
        if (count > 200)
            bottom = y;
        else if (bottom >= 0)
            break;
    }
    if (bottom < 0)
        return false;
    memmove(t->pixels, t->pixels + top * WIDTH, (size_t)(bottom + 1 - top) * WIDTH);
    // Its few colours get numbers from 1 on.
    uint8_t number[256] = {0};
    int count = 0;
    for (int i = 0; i < WIDTH * (bottom + 1 - top); i++) {
        int c = t->pixels[i];
        if (c && !number[c]) {
            if (++count == TITLE_COLORS)
                return false;
            number[c] = (uint8_t)count;
            for (int part = 0; part < 3; part++)
                t->colors[count][part] =
                    (uint8_t)((pal[3 * c + part] & 63) << 2 | (pal[3 * c + part] & 63) >> 4);
        }
        t->pixels[i] = number[c];
    }
    t->height = bottom + 1 - top;
    // Nothing beside it.
    int left = WIDTH, right = 0;
    for (int i = 0; i < WIDTH * t->height; i++)
        if (t->pixels[i]) {
            left = i % WIDTH < left ? i % WIDTH : left;
            right = i % WIDTH > right ? i % WIDTH : right;
        }
    t->width = right + 1 - left;
    for (int y = 0; y < t->height; y++)
        memmove(t->pixels + y * t->width, t->pixels + y * WIDTH + left, t->width);
    return true;
}
