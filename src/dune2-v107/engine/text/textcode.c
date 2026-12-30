/* The text codec, which packs frequent pairs of letters into one byte,
 * and the lookup of a string in a table of strings.
 *
 * Resident segment 2267 (directory row 49), 0002..013B. One original
 * source file; the names are assigned, not historical.
 *
 * Main data: text_first and text_second (textdata.c). A byte with the top
 * bit set holds in bits 3..6 the number of a first letter in text_first
 * and in bits 0..2 the number of its follower among the eight of that
 * letter in text_second. */
#include "dune2.h"
#include "e_text.h"

/* Marks a byte that stands for a pair of letters. */
#define PAIR_BIT    128
/* Written before a byte above 127 of the source. */
#define CODE_ESCAPE 27

/* v1.07: new. Undo the escape of text_encode, in the result of
 * text_decode: CODE_ESCAPE and a byte become the byte plus 127. The
 * letters with accents of the other languages need it.
 *
 * ORIGINAL: after a CODE_ESCAPE at the end of the text the 0 behind it is
 * taken for its byte, and the loop goes on past the text. */
void far text_unescape(const char far *source, char far *destination)
{
    if (source && destination) {
        while (*source) {
            if (*source == CODE_ESCAPE) {
                source++;
                *destination = *source + 127;
            } else
                *destination = *source;
            source++;
            destination++;
        }
        *destination = 0;
    }
}

/* [2267:0002] Pack a NUL-terminated string: each pair of letters that
 * the tables have becomes one byte. A byte above 127 is written as
 * CODE_ESCAPE and the byte less 127 (v1.07: v1.0 took 128, so that
 * character 128 ended the string). Nothing in the program calls it.
 *
 *   returns  the length of the result
 *
 * ORIGINAL: the searches go on after a match; no follower occurs twice
 * for a letter, so nothing changes by that. */
int far text_encode(const unsigned char far *source,
                    unsigned char far *destination)
{
    register int length = 0;
    register unsigned char current;
    unsigned char next;
    int first, second;

    while ((current = *source, source++, next = *source, current) != 0) {
        if (current > 127) {
            *destination++ = CODE_ESCAPE;
            length++;
            current += 129;
        } else {
            /* 16 first letters with 8 followers each. */
            for (first = 0; first < 16; first++) {
                if (text_first[first] == current) {
                    for (second = 0; second < 8; second++) {
                        if (text_second[(first << 3) + second] == next) {
                            current = (first << 3) | second | PAIR_BIT;
                            source++;
                        }
                    }
                }
            }
        }
        *destination++ = current;
        length++;
    }
    *destination = 0;
    return length;
}

/* [2267:00A5] Expand a string of the codec; the other bytes are copied.
 *
 *   returns  the length of the result
 *
 * ORIGINAL: CODE_ESCAPE is copied like any byte, so the escape of
 * text_encode is not undone here. */
int far text_decode(const char far *source, char far *destination)
{
    register int length = 0;
    register int first;
    register int current;

    while ((current = *source, source++, current) != 0) {
        if (current & PAIR_BIT) {
            current &= 127;
            first = (current & 120) >> 3;
            *destination++ = text_first[first];
            length++;
            current = (char)text_second[(first << 3) + (current & 7)];
        }
        *destination++ = current;
        length++;
    }
    *destination++ = 0;
    return length;
}

/* [2267:0110] String number `index` of a table of strings. The table
 * starts with one 16-bit offset for each string, counted from its
 * start. */
const char far *far text_at(const char far *resource, unsigned int index)
{
    const unsigned far *offsets = (const unsigned far *)resource;

    return resource + offsets[index];
}
