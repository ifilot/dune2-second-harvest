#include "decode.h"
#include <stdio.h>
#include <string.h>

#include "text_tables.inc"

unsigned word_at(Span b, size_t at) {
    need(at + 2 <= b.size, "a file is too short");
    return b.data[at] | b.data[at + 1] << 8;
}

uint32_t long_at(Span b, size_t at) {
    return word_at(b, at) | (uint32_t)word_at(b, at + 2) << 16;
}

uint32_t big_long_at(Span b, size_t at) {
    need(at + 4 <= b.size, "a file is too short");
    return (uint32_t)b.data[at] << 24 | b.data[at + 1] << 16 | b.data[at + 2] << 8 | b.data[at + 3];
}

Span part(Span b, size_t at, size_t size) {
    need(at <= b.size && size <= b.size - at, "a part of a file is outside it");
    return (Span){b.data + at, size};
}

Span pak_member(Span pak, const char *name) {
    size_t at = 0;
    for (;;) {
        uint32_t offset = long_at(pak, at);
        if (!offset)
            return (Span){0};
        at += 4;
        const char *own = (const char *)pak.data + at;
        const uint8_t *end = memchr(own, 0, pak.size - at);
        need(end != NULL, "the list of an archive is damaged");
        at = (size_t)(end - pak.data) + 1;
        if (!strcmp(own, name)) {
            uint32_t next = long_at(pak, at);
            if (!next)
                next = (uint32_t)pak.size;
            need(next >= offset, "the list of an archive is out of order");
            return part(pak, offset, next - offset);
        }
    }
}

Span iff_chunk(Span form, const char type[4], const char tag[4]) {
    need(form.size >= 12 && !memcmp(form.data, "FORM", 4) && !memcmp(form.data + 8, type, 4),
         "a file is not the FORM it should be");
    for (size_t at = 12; at + 8 <= form.size;) {
        uint32_t size = big_long_at(form, at + 4);
        Span chunk = part(form, at + 8, size);
        if (!memcmp(form.data + at, tag, 4))
            return chunk;
        at += 8 + (size_t)size + (size & 1);
    }
    decode_failed("a part of a FORM is missing");
}

// ---- Compression ----

size_t lcw_decode(Span from, uint8_t *to, size_t room) {
    size_t p = 0, made = 0;
    for (;;) {
        need(p < from.size, "packed data has no end");
        unsigned op = from.data[p++];
        size_t count, source;
        if (op == 0x80)
            return made;
        if (op < 0x80) { // back from here
            need(p < from.size, "packed data is cut off");
            count = (op >> 4) + 3;
            size_t distance = (op & 15) << 8 | from.data[p++];
            need(distance && distance <= made, "packed data copies from outside");
            source = made - distance;
        } else if (op < 0xc0) { // as it is
            count = op & 63;
            Span literal = part(from, p, count);
            need(count <= room - made, "unpacked data is too long");
            memcpy(to + made, literal.data, count);
            p += count;
            made += count;
            continue;
        } else if (op == 0xfe) { // one value
            count = word_at(from, p);
            need(p + 2 < from.size && count <= room - made, "unpacked data is too long");
            memset(to + made, from.data[p + 2], count);
            p += 3;
            made += count;
            continue;
        } else { // from a place
            if (op == 0xff) {
                count = word_at(from, p);
                p += 2;
            } else
                count = (op & 63) + 3;
            source = word_at(from, p);
            p += 2;
            need(source < made || !count, "packed data copies from outside");
        }
        need(count <= room - made, "unpacked data is too long");
        while (count--) // byte by byte: it may run into itself
            to[made++] = to[source++];
    }
}

// Format 40: what changes from one frame to the next.
static void xor_delta(uint8_t *frame, size_t size, Span delta) {
    size_t p = 0, at = 0;
    for (;;) {
        need(p < delta.size, "a frame has no end");
        unsigned op = delta.data[p++], count;
        bool fill = false;
        if (!op) {
            count = word_at(delta, p) & 255;
            p++;
            fill = true;
        } else if (op < 0x80)
            count = op;
        else if (op > 0x80) {
            at += op & 127;
            need(at <= size, "a frame is too long");
            continue;
        } else {
            unsigned w = word_at(delta, p);
            p += 2;
            if (!w)
                return;
            if (w < 0x8000) {
                at += w;
                need(at <= size, "a frame is too long");
                continue;
            }
            count = w & 0x3fff;
            fill = w & 0x4000;
        }
        Span values = part(delta, p, fill ? 1 : count);
        need(count <= size - at, "a frame is too long");
        for (unsigned i = 0; i < count; i++)
            frame[at++] ^= values.data[fill ? 0 : i];
        p += values.size;
    }
}

// ---- Pictures ----

Span cps_palette(Span file) {
    unsigned size = word_at(file, 8);
    need(!size || size == 768, "the palette of a picture has another size");
    return part(file, 10, size);
}

void cps_decode(Span file, uint8_t pixels[64000]) {
    need(word_at(file, 0) + 2 == file.size && word_at(file, 2) == 4 && long_at(file, 4) == 64000,
         "a picture has another format");
    size_t head = 10 + cps_palette(file).size;
    need(lcw_decode(part(file, head, file.size - head), pixels, 64000) == 64000,
         "a picture is too small");
}

Shape *shp_decode(Span file, int *count) {
    *count = (int)word_at(file, 0);
    Shape *shapes = decode_room((size_t)*count * sizeof *shapes);
    uint8_t *lines = decode_room(65536);
    // The places are words from the start of the file in v1.0, and in v1.07
    // long ones from behind the count, with one more for the end.
    const bool late = file.size >= 6 && long_at(file, 2) == 4 * ((uint32_t)*count + 1);
    for (int i = 0; i < *count; i++) {
        size_t at = late ? long_at(file, 2 + 4 * (size_t)i) + 2 : word_at(file, 2 + 2 * (size_t)i);
        if (!at)
            continue;
        Span head = part(file, at, 10);
        Shape *s = shapes + i;
        unsigned size = word_at(head, 6), unpacked = word_at(head, 8);
        s->flags = (int)word_at(head, 0);
        s->height = head.data[2];
        s->width = (int)word_at(head, 3);
        need(!(s->flags & ~3) && head.data[5] == s->height && s->height && s->width &&
                 s->width <= 320 && size >= 10,
             "a shape has another format");
        Span body = part(file, at + 10, size - 10), colors = {0};
        if (s->flags & 1) {
            colors = part(body, 0, 16);
            body = part(body, 16, body.size - 16);
        }
        if (!(s->flags & 2)) {
            size_t made = lcw_decode(body, lines, 65536);
            need(made == unpacked, "a shape has another size");
            body = (Span){lines, made};
        }
        s->pixels = decode_room((size_t)s->width * s->height);
        size_t p = 0;
        for (int y = 0; y < s->height; y++)
            for (int x = 0; x < s->width;) {
                need(p < body.size, "a shape is cut off");
                unsigned v = body.data[p++];
                if (v) {
                    need(!colors.size || v < 16, "a shape has a wrong color");
                    s->pixels[y * s->width + x++] = colors.size ? colors.data[v] : (uint8_t)v;
                } else { // so many empty ones
                    need(p < body.size && body.data[p] && body.data[p] <= s->width - x,
                         "a line of a shape is too long");
                    x += body.data[p++];
                }
            }
    }
    return shapes;
}

Movie wsa_head(Span file) {
    Movie m = {(int)word_at(file, 0), (int)word_at(file, 2), (int)word_at(file, 4),
               (int)word_at(file, 6)};
    // Of v1.07: two bytes more than in v1.0, for flags. 1: a palette follows.
    need(!word_at(file, 8) && m.frames && m.width && m.width <= 320 && m.height && m.height <= 200,
         "an animation has another format");
    return m;
}

void wsa_decode(Span file, const uint8_t *seed, uint8_t *to, int frames) {
    enum { WSA_HEAD = 10 };
    Movie m = wsa_head(file);
    size_t size = (size_t)m.width * m.height;
    uint8_t *delta = decode_room(65536);
    for (int i = 0; i < frames; i++, to += size) {
        uint32_t from = long_at(file, WSA_HEAD + 4 * (size_t)i), end = long_at(file, WSA_HEAD + 4 + 4 * (size_t)i);
        if (i)
            memcpy(to, to - size, size);
        else if (seed)
            memcpy(to, seed, size);
        else
            memset(to, 0, size);
        if (!from && !i) // it goes on from the animation before
            continue;
        need(from < end, "the frames of an animation are out of order");
        size_t made = lcw_decode(part(file, from, end - from), delta, 65536);
        xor_delta(to, size, (Span){delta, made});
    }
}

uint8_t *icn_decode(Span file, int *count) {
    Span info = iff_chunk(file, "ICON", "SINF"), set = iff_chunk(file, "ICON", "SSET");
    Span palettes = iff_chunk(file, "ICON", "RPAL"), table = iff_chunk(file, "ICON", "RTBL");
    need(info.size == 4 && info.data[0] << info.data[2] == 16 &&
             info.data[1] << info.data[2] == 16 && info.data[3] == 4 && set.size > 8,
         "the tiles have another format");
    set = part(set, 8, set.size - 8);
    *count = (int)(set.size / 128);
    need(set.size % 128 == 0 && table.size == (size_t)*count, "the tiles do not add up");
    uint8_t *tiles = decode_room((size_t)*count * 256), *to = tiles;
    for (int i = 0; i < *count; i++) {
        Span colors = part(palettes, 16 * (size_t)table.data[i], 16);
        for (int b = 0; b < 128; b++) {
            *to++ = colors.data[set.data[i * 128 + b] >> 4];
            *to++ = colors.data[set.data[i * 128 + b] & 15];
        }
    }
    return tiles;
}

int icon_group(Span file, int number, int *tiles, int room) {
    int groups = (int)word_at(file, 0);
    need(number < groups, "ICON.MAP has too few groups");
    size_t from = word_at(file, 2 * (size_t)number);
    size_t end = number + 1 < groups ? word_at(file, 2 * (size_t)number + 2) : file.size / 2;
    need(from <= end && end - from <= (size_t)room, "a group of ICON.MAP is too long");
    for (size_t i = from; i < end; i++)
        *tiles++ = (int)word_at(file, 2 * i);
    return (int)(end - from);
}

void fnt_decode(Span file, Font *font) {
    need(word_at(file, 0) == file.size && word_at(file, 2) == 0x500, "a font has another format");
    size_t offsets = word_at(file, 6), widths = word_at(file, 8), rows = word_at(file, 12);
    size_t head = word_at(file, 4), count = (widths - offsets) / 2;
    need(widths > offsets && count <= 256, "a font has another format");
    font->height = part(file, 4 + head, 1).data[0];
    memset(font->glyphs, 0, sizeof font->glyphs);
    for (size_t i = 0; i < count; i++) {
        size_t at = word_at(file, offsets + 2 * i);
        int width = part(file, widths + i, 1).data[0];
        Span extent = part(file, rows + 2 * i, 2);
        if (!at || !width)
            continue;
        size_t stride = (size_t)(width + 1) / 2;
        Span nibbles = part(file, at, stride * extent.data[1]);
        need(extent.data[0] + extent.data[1] <= font->height, "a letter is too high");
        Shape *s = font->glyphs + i;
        *s = (Shape){width, font->height, 0, decode_room((size_t)width * font->height)};
        for (int y = 0; y < extent.data[1]; y++)
            for (int x = 0; x < width; x++) {
                uint8_t b = nibbles.data[y * stride + x / 2];
                s->pixels[(extent.data[0] + y) * width + x] = x & 1 ? b >> 4 : b & 15;
            }
    }
}

// ---- Sound ----

Sound voc_decode(Span file) {
    need(file.size > 26 && !memcmp(file.data, "Creative Voice File\x1a", 20),
         "a voice has another format");
    size_t start = word_at(file, 20);
    int divisor = -1, quiet = -1;
    Sound s = {0};
    // First the rate, then the size, then the bytes. A pause has a rate of
    // its own and may come first.
    for (int pass = 0; pass < 3; pass++) {
        size_t at = start, made = 0;
        for (;;) {
            unsigned kind = part(file, at, 1).data[0];
            if (!kind)
                break;
            need(kind == 1 || kind == 3, "a voice has a part of another kind");
            size_t size = long_at(file, at) >> 8;
            Span body = part(file, at + 4, size);
            need(size >= 3, "a voice is damaged");
            at += 4 + size;
            if (!pass) {
                if (kind == 1) {
                    need(!body.data[1] && (divisor < 0 || divisor == body.data[0]),
                         "a voice has several rates");
                    divisor = body.data[0];
                } else if (quiet < 0)
                    quiet = body.data[2];
            } else if (kind == 1) {
                if (pass == 2)
                    memcpy(s.samples + made, body.data + 2, size - 2);
                made += size - 2;
            } else {
                unsigned from = 256 - body.data[2], to = 256 - (unsigned)divisor;
                size_t pause = (2 * (size_t)(word_at(body, 0) + 1) * from + to) / (2 * to);
                if (pass == 2)
                    memset(s.samples + made, 0x80, pause);
                made += pause;
            }
        }
        if (!pass) {
            divisor = divisor < 0 ? quiet : divisor;
            need(divisor >= 0, "a voice is empty");
        } else if (pass == 1) {
            s.samples = decode_room(made + 1);
            s.size = made;
        }
    }
    int parts = 256 - divisor;
    s.rate = (2000000 + parts) / (2 * parts);
    return s;
}

// ---- Texts ----

int text_count(Span table) { return (int)word_at(table, 0) / 2; }

// text_decode of textcode.c: a byte from 128 up stands for two letters.
char *text_unpack(Span packed) {
    size_t size = 0, made = 0;
    while (size < packed.size && packed.data[size])
        size++;
    need(size < packed.size, "a text has no end");
    char *text = decode_room(2 * size + 1);
    for (size_t i = 0; i < size; i++) {
        unsigned c = packed.data[i];
        if (c & 128) {
            text[made++] = (char)text_first[c >> 3 & 15];
            c = text_second[c & 127];
        }
        text[made++] = (char)c;
    }
    return text;
}

char *text_line(Span table, int k) {
    need(k >= 0 && k < text_count(table), "a table of texts is too short");
    size_t at = word_at(table, 2 * (size_t)k);
    need(at < table.size, "a text is outside its table");
    return text_unpack(part(table, at, table.size - at));
}

static char *strip(char *from, char *end) {
    while (from < end && (*from == ' ' || *from == '\t'))
        from++;
    while (end > from && (end[-1] == ' ' || end[-1] == '\t'))
        end--;
    *end = 0;
    return from;
}

Ini ini_read(Span text, bool only_entries) {
    int lines = 1;
    char *copy = decode_room(text.size + 1), *end = copy + text.size;
    memcpy(copy, text.data, text.size);
    for (char *p = copy; p < end; p++)
        lines += *p == '\n' || *p == '\r';
    Ini ini = {decode_room((size_t)lines * sizeof *ini.entries), 0};
    const char *section = "";
    for (char *line = copy, *next; line < end; line = next) {
        size_t length = strcspn(line, "\r\n");
        next = line + length + (line + length < end);
        line[length] = 0;
        char *close = line + length, *equals = strchr(line, '=');
        if (*line == '[') {
            char *last = strchr(line, ']');
            need(last != NULL, "a section has no name");
            *last = 0;
            section = line + 1;
        } else if (equals && *line != ';' && *line != '#') {
            char *key = strip(line, equals);
            for (char *p = key; *p; p++)
                if (*p >= 'A' && *p <= 'Z')
                    *p += 32;
            ini.entries[ini.count++] = (Entry){section, key, strip(equals + 1, close)};
        } else
            need(only_entries || !*strip(line, close) || *line == ';', "a line is not understood");
    }
    return ini;
}

bool ini_has(const Ini *ini, const char *section) {
    for (int i = 0; i < ini->count; i++)
        if (!strcmp(ini->entries[i].section, section))
            return true;
    return false;
}

const char *ini_value(const Ini *ini, const char *section, const char *key) {
    for (int i = 0; i < ini->count; i++)
        if (!strcmp(ini->entries[i].section, section) && !strcmp(ini->entries[i].key, key))
            return ini->entries[i].value;
    return NULL;
}
