/* Reader and writers of INI text: [section] lines, key=value lines and
 * comments from ';' on. All of them work on a text in memory that ends in
 * a NUL.
 *
 * Segment 32FC (overlay, directory row 206), 0000..085A, one original
 * source file; the names are assigned, not historical. Literals at
 * DS:2678..26A3.
 *
 * How the routines relate: ini_number and both writers use ini_get;
 * ini_get reads the text line by line with ini_line, which calls ini_trim.
 * The writers change the text in place; they are not told how large the
 * buffer is.
 *
 * Build: -ml -d.
 * EXACT: -d, "\r\n" is the end of "\r\n[%s]\r\n" and ";" the end of "];". */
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
int far ini_line(Text far *source, Text out, int size);

#include "g_saves.h"

#define INI_LINE_SIZE 120 /* room for a line, with the NUL */
#define INI_NAME_SIZE 30  /* room for a section or key name */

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
 * DEFECT: to find out whether the section exists, the names of all its
 * keys are listed into line, and ini_get does not count the separators:
 * a section with many keys overruns the stack frame.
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
 * compared without regard to case.
 *
 *   fallback  copied to out before the search, if both are not null
 *   out       with a key: receives the value; without: receives the names
 *             of all keys, each ended by a NUL, the list by one more
 *   size      room in out; 0 with a key: the value is not copied
 *   returns   the start of the line of the key; without a key, of the line
 *             after the section header; null if not found
 *
 * ORIGINAL: a value that fills size bytes is copied without a NUL.
 * DEFECT: a section name is not held to the size of name.
 * DEFECT: value is trimmed for every line of the section, but it is set only
 * by a line with a key; before the first one it holds what the stack held. */
Text far ini_get(Text section, Text key, Text fallback, Text out, int size,
                 Text source)
{
    Text p, found;
    char line[INI_LINE_SIZE], name[INI_NAME_SIZE], value[INI_LINE_SIZE];
    register int i;
    if (out) {
        if (fallback) strncpy(out, fallback, size);
        out[size - 1] = 0;
    }
    for (;;) {
        /* Take the lines until one is the header of the section. */
        found = source;
        if (ini_line(&source, line, INI_LINE_SIZE) < 0) {
            found = 0;
            break;
        }
        /* The name of a section header line: the text up to ']'. */
        name[0] = 0;
        p = line;
        i = 0;
        if (*p++ == '[') {
            while (!strchr("];", *p))
                name[i++] = *p++;
            if (*p != ']') i = 0;
            name[i] = 0;
        }
        if (!stricmp(name, section)) {
            found = source;
            /* Look for the key, up to the next header. */
            if (key) {
                for (;;) {
                    found = source;
                    if (ini_line(&source, line, INI_LINE_SIZE) < 0) {
                        found = 0;
                        break;
                    }
                    if (*line == '[') {
                        found = 0;
                        break;
                    }
                    /* Split the line at '='; ';' ends either part. */
                    name[0] = 0;
                    p = line;
                    i = 0;
                    while (i < INI_NAME_SIZE - 1 && !strchr(";=", *p))
                        name[i++] = *p++;
                    if (*p != '=') i = 0;
                    name[i] = 0;
                    if (i) {
                        p++;
                        i = 0;
                        value[0] = 0;
                        while (i < INI_LINE_SIZE - 1 && !strchr(";", *p))
                            value[i++] = *p++;
                        value[i] = 0;
                    }
                    ini_trim(name);
                    ini_trim(value);
                    if (!stricmp(name, key)) {
                        if (size) strncpy(out, value, size);
                        return found;
                    }
                }
            } else {
                /* No key given: list the names of all keys. */
                found = source;
                if (out) {
                    for (;;) {
                        if (ini_line(&source, line, INI_LINE_SIZE) < 0) break;
                        if (*line == '[') break;
                        if (strchr(line, '=')) {
                            /* The name, up to INI_NAME_SIZE - 1 bytes. The
                             * 's' of the format has no effect. */
                            sscanf(line, "%29[^=;]s", name);
                            ini_trim(name);
                            if (strlen(name) < size) {
                                strcpy(out, name);
                                out += strlen(name) + 1;
                                *out = 0;
                                size -= strlen(name);
                            } else
                                break;
                        }
                    }
                    *out++ = 0;
                    *out++ = 0;
                }
            }
            break;
        }
    }
    return found;
}

/* [32FC:06DB] Copy the next line of a text, without its comment and line
 * break, trimmed, and move *source past the line and all line breaks that
 * follow it. A line longer than size - 1 is cut; the rest comes next.
 *
 *   returns  the length of the copy, or -1 at the end of the text */
int far ini_line(Text far *source, Text out, int size)
{
    Text dest;
    char c;
    int comment;
    Text p;
    register int count, ended;
    p = *source;
    dest = out;
    count = 0;
    comment = 0;
    ended = 0;
    while (size - 1 > count) {
        c = *p;
        if (!c && !count) {
            if (ended) break;
            *dest = 0;
            *source = p;
            return -1;
        }
        if (!c) break;
        p++;
        if (ended) {
            if (c != '\r' && c != '\n') {
                p--;
                break;
            }
            continue;
        }
        if (comment) {
            if (c == '\r' || c == '\n') ended = 1;
            continue;
        }
        if (c == '\r' || c == '\n') {
            ended = 1;
            continue;
        }
        if (c == ';') {
            comment = 1;
            continue;
        }
        *dest++ = c;
        count++;
    }
    *dest = 0;
    ini_trim(out);
    *source = p;
    return strlen(out);
}

/* [32FC:07EF] Remove white space at both ends of a text, in place. */
void far ini_trim(Text text)
{
    while (isspace(*text))
        strcpy(text, text + 1);
    /* DEFECT: with an empty text this tests the byte in front of it, and
     * clears it if it is white space. */
    while (isspace(text[strlen(text) - 1]))
        text[strlen(text) - 1] = 0;
}
