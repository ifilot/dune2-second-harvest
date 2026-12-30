/* The text resource of the game (a table of strings, one for each number,
 * which are not packed) and the reader of a file of packed strings: the
 * mission texts of the houses, TEXTA, TEXTH and TEXTO.
 *
 * Resident segment 0DA3 (directory row 16), 000B..0190. One original
 * source file; the names are assigned, not historical. The bytes
 * 0DA3:0000..000A belong to the file before it.
 *
 * Main data: text_resource [DS:3466], the loaded resource, or null. */
#include <string.h>
#include "dune2.h"
#include "g_data.h"
#include "g_flow.h"
#include "g_menus.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"

/* [0DA3:000B] Release the loaded text resource and, unless the name is
 * null, load another: the file of that name with the extension of the
 * language. */
void far text_resource_load(Text name)
{
    if (text_resource) {
        memory_release(text_resource);
        text_resource = 0;
    }
    if (name) text_resource = resource_load(language_file_name(name), 0);
}

/* [0DA3:005D] String number `index` of the text resource, or null when
 * none is loaded. */
Text far text_string(unsigned index)
{
    if (text_resource) return (Text)text_at(text_resource, index);
    return 0;
}

/* [0DA3:0086] Read one string of a file of packed strings (textcode.c)
 * into `buffer` and expand it there. The file starts with a table of
 * 16-bit offsets. The packed text is read, moved to the end of the buffer
 * and expanded to its start.
 *
 *   index     number of the entry
 *   capacity  size of the buffer (signed)
 *   returns   length of the expanded text, or 0 when the name, the
 *             buffer or the capacity is missing */
int far help_text(Text name, unsigned index, Text buffer,
                  register int capacity)
{
    int offset;
    unsigned length;
    Text source;
    register int handle;

    if (name && buffer && capacity) {
        source = buffer;
        handle = file_open(name, FILE_READ);
        file_seek(handle, index << 1, FILE_SEEK_START);
        file_read(handle, &offset, 2);
        offset = offset; /* EXACT, ORIGINAL: has no effect */
        file_seek(handle, offset, FILE_SEEK_START);
        file_read(handle, source, capacity);
        file_close(handle);
        length = strlen(source);
        /* The packed text and its NUL, to the end of the buffer. */
        source = source + (capacity - length) - 1;
        memory_copy(buffer, source, (long)length + 1);
        return text_decode(source, buffer);
    }
    return 0;
}
