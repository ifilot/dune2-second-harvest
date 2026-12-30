/* Reader and writers of INI text: [section] lines and key=value lines. All
 * of them work on a text in memory that ends in a NUL.
 * v1.07: there are no comments any more; v1.0 took ';' for the start of one.
 *
 * Segment 32FC (overlay, directory row 206), 0000..085A, one original
 * source file; the names are assigned, not historical. Literals at
 * DS:2678..26A3.
 *
 * How the routines relate: ini_number and both writers use ini_get;
 * ini_get searches the text itself (v1.07) and calls ini_trim.
 * The writers change the text in place; they are not told how large the
 * buffer is.
 *
 * Build: -ml -d.
 * EXACT: -d, "\r\n" is the end of "\r\n[%s]\r\n". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "dune2.h"

/* EXACT: the order of first declaration is the order of the overlay
 * entries. */
int far ini_number(Text section, Text key, int fallback, Text source);
Text far ini_get(Text section, Text key, Text fallback, Text out, int size,
                 Text source);
void far ini_trim(Text text);
int far ini_write_string(Text section, Text key, Text value, Text source);
int far ini_write_number(Text section, Text key, int value, Text source);

#include "g_saves.h"
#include "e_memory.h"

#define INI_LINE_SIZE 120 /* room for a line, with the NUL */
#define INI_NAME_SIZE 50  /* v1.07: room for "[section]"; was 30 */

/* [32FC:0000] The value of a key as a decimal number.
 *
 *   returns  fallback if the key is not found */
int far ini_number(Text section, Text key, int fallback, Text source)
{
    char value[16];
    sprintf(value, "%d", fallback);
    ini_get(section, key, value, value, 15, source);
    return atoi(value);
}

/* [32FC:0055] Set key=value in a section as a decimal number. The old line
 * of the key is removed; the new line goes where it was, or right after
 * the section header. A missing section is added at the end.
 *
 *   returns  1
 *
 * v1.07: its caller, the writer of scenarios, is gone.
 * Nothing in the program calls it.
 *
 * DEFECT: to find out whether the section exists, the names of all its
 * keys are listed into line, and ini_get does not hold the list to the size
 * at all (v1.07): a section with many keys overruns the stack frame.
 * ORIGINAL: a null key is not refused. */
int far ini_write_number(Text section, Text key, int value, Text source)
{
    Text found;
    char line[INI_LINE_SIZE];
    register int length;

    if (!source || !section) return 1;
    found = ini_get(section, 0, 0, line, INI_LINE_SIZE - 1, source);
    if (!found && key) {
        sprintf(line, "\r\n[%s]\r\n", section);
        strcat(source, line);
    }
    found = ini_get(section, key, 0, 0, 0, source);
    if (found) {
        /* Delete the old key line.
         * ORIGINAL: nothing is deleted if found begins with the break. */
        length = strcspn(found, "\r\n");
        if (length) strcpy(found, found + length + 1);
        if (*found == '\n') strcpy(found, found + 1);
    } else {
        /* No such key: insert right after the section header. */
        found = ini_get(section, 0, 0, 0, 0, source);
    }
    sprintf(line, "%s=%d\r\n", key, value);
    memmove(found + strlen(line), found, strlen(found) + 1);
    strncpy(found, line, strlen(line));
    return 1;
}

/* [32FC:0209] Set key=value in a section, like ini_write_number.
 *
 *   value    null: only remove the line of the key
 *   returns  1
 *
 * No list of keys is made here. ORIGINAL: a null key is not refused. */
int far ini_write_string(Text section, Text key, Text value, Text source)
{
    Text found;
    char line[INI_LINE_SIZE];
    register int length;

    if (!source || !section) return 1;
    found = ini_get(section, 0, 0, 0, 0, source);
    if (!found && key) {
        sprintf(line, "\r\n[%s]\r\n", section);
        strcat(source, line);
    }
    found = ini_get(section, key, 0, 0, 0, source);
    if (found) {
        length = strcspn(found, "\r\n");
        if (length) strcpy(found, found + length + 1);
        if (*found == '\n') strcpy(found, found + 1);
    } else {
        found = ini_get(section, 0, 0, 0, 0, source);
    }
    if (value) {
        sprintf(line, "%s=%s\r\n", key, value);
        memmove(found + strlen(line), found, strlen(found) + 1);
        memcpy(found, line, strlen(line));
    }
    return 1;
}

/* [32FC:03C8] Find a section and, if key is not null, a key in it. Names are
 * compared without regard to case, but for the first letter of the key.
 *
 *   fallback  copied to out before the search, if both are not null
 *   out       with a key: receives the value; without: receives the names
 *             of all keys, each ended by a NUL, the list by one more; not
 *             if it is null
 *   size      room in out; only fallback is held to it
 *   returns   the start of the line of the key; without a key, of the first
 *             text after the section header; null if not found
 *
 * v1.07: written anew. It searches the text for '[', for the first letter
 * of the key and for '=' instead of copying it line by line with ini_line,
 * which is gone. What the new way does otherwise:
 * - ';' has no meaning any more. A line behind one, ";1=...", is a line
 *   with the key ";1", and a comment behind a value belongs to the value.
 * - A line may be longer than 119 characters.
 * - An empty value leaves fallback in out; v1.0 gave an empty text.
 *
 * ORIGINAL: a line has to end in a CR; the value of a last line without
 * one is not copied. A header is found only behind a CR or LF, so for one
 * at the start of the text the byte in front of the text decides.
 * ORIGINAL: a value or a list of names longer than size is copied whole.
 * DEFECT: a section name is not held to the size of header. */
Text far ini_get(Text section, Text key, Text fallback, Text out, int size,
                 Text source)
{
    Text p, end, found, next;
    char before, after;
    int count;
    char header[INI_NAME_SIZE];
    register int length, key_length;

    if (out) {
        if (fallback) strncpy(out, fallback, size);
        out[size - 1] = 0;
    }
    if (!source)
        return 0;
    else
        source = memory_normalize(source);
    sprintf(header, "[%s]", section);
    strupr(header);
    length = strlen(header);
    found = source;
    p = source;
    /* Find the header at the start of a line. */
    for (;;) {
        p = strchr(p, '[');
        if (!p) return 0;
        before = p[-1];
        if (!memicmp(p, header, length) &&
            (before == '\n' || before == '\r')) {
            p += length;
            while (isspace(*p))
                p++;
            /* The end of the section: the next '[' at the start of a line,
             * or the last byte of the text. */
            next = strchr(p, '[');
            for (;;) {
                if (next) {
                    before = next[-1];
                    if (before == '\n' || before == '\r') break;
                    next = strchr(next + 1, '[');
                } else {
                    next = p + strlen(p) - 1;
                    break;
                }
            }
            if (key) {
                /* Find the key at the start of a line, with '=' or white
                 * space behind it. */
                found = p;
                key_length = strlen(key);
                for (;;) {
                    p = strchr(p, *key);
                    if (!p || p >= next) return 0;
                    before = p[-1];
                    after = p[key_length];
                    if (!memicmp(p, key, key_length) &&
                        (before == '\n' || before == '\r') &&
                        (after == '=' || isspace(after))) {
                        /* The value: from '=' to the end of the line. */
                        found = p;
                        p += key_length;
                        p = strchr(p, '=');
                        end = strchr(p, '\r');
                        if (end < p) return found;
                        p++;
                        end = strchr(p, '\r');
                        while (isspace(*p)) {
                            if (p >= end) return found;
                            p++;
                        }
                        length = end - p;
                        if (out) {
                            memcpy(out, p, length);
                            out[length] = 0;
                            ini_trim(out);
                        }
                        return found;
                    }
                    p++;
                }
            } else {
                /* No key given: list what stands in front of each '='. */
                found = p;
                if (out) {
                    while (p && p < next) {
                        end = strchr(p, '=');
                        if (end && end < next) {
                            count = end - p;
                            memcpy(out, p, count);
                            out[count] = 0;
                            ini_trim(out);
                            out += strlen(out) + 1;
                            p = strchr(end, '\r');
                            if (!p) break;
                            p++;
                            if (*p == '\n') p++;
                        } else
                            break;
                    }
                    *out++ = 0;
                    *out++ = 0;
                }
                break;
            }
        } else
            p++;
    }
    return found;
}

/* [32FC:07EF] Remove white space at both ends of a text, in place.
 *
 * v1.07: a null pointer is passed over, and an empty text has no last
 * character to test. */
void far ini_trim(Text text)
{
    Text end;
    register int length;

    if (!text) return;
    text = memory_normalize(text);
    while (isspace(*text))
        strcpy(text, text + 1);
    length = strlen(text);
    if (length) {
        end = text + length - 1;
        do {
            if (!isspace(*end)) break;
            *end = 0;
            end--;
        } while (end > text);
    }
}
