/* The configuration file DUNE.CFG: 10 bytes (Config, file.h), encoded,
 * with a checksum. The setup program writes it, the game reads it.
 *
 * Resident segment 224B (directory row 47), 0006..0173. One original
 * source file; the names are assigned, not historical.
 *
 * Build: bcc -ml -y. */
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include "dune2.h"
#include "e_files.h"

/* The first eight bytes of the record are encoded; the last byte is the
 * checksum. Both are combined with the same mask. */
#define ENCODED_BYTES 8
#define CHECKSUM_PLACE 9
#define ENCODE_MASK 0xA5

/* [224B:0006] Encode the record and write it to a file; 1 if all of it
 * was written, else 0. Nothing in the program calls it.
 *
 * ORIGINAL: the record of the caller stays encoded, and the result of
 * file_open is not tested. */
int far config_write(const char far *name, Config far *config)
{
    int result;
    register int handle;

    config_encode((unsigned char far *)config);
    handle = file_open(name, FILE_WRITE);
    result = file_write(handle, config, sizeof(Config)) == sizeof(Config);
    file_close(handle);
    return result;
}

/* [224B:0068] Read a record and decode it; 1, or 0 if the file is missing
 * or too short or the checksum is wrong. It uses the C library and not
 * file.c, whose tables are not set up yet when main calls it. */
int far config_read(const char far *name, Config far *config)
{
    int result;
    register int handle;

    handle = open(name, O_RDONLY | O_BINARY, S_IREAD);
    if (handle == -1) return 0;
    result = read(handle, config, sizeof(Config));
    close(handle);
    if (result != sizeof(Config)) return 0;
    return config_decode((unsigned char far *)config);
}

/* [224B:00C9] Encode a record where it is. The checksum is the sum of the
 * first eight bytes before the encoding; the ninth byte is left alone.
 * Each byte is increased by a number that runs from 7 down to 0 and then
 * combined with the mask. */
void far config_encode(unsigned char far *config)
{
    unsigned char far *p;
    unsigned char checksum = 0;
    register unsigned char count;

    p = config;
    count = ENCODED_BYTES;
    while (count--) {
        checksum += *p;
        *p += count;
        *p++ ^= ENCODE_MASK;
    }
    config[CHECKSUM_PLACE] = checksum ^ ENCODE_MASK;
}

/* [224B:0114] Decode a record where it is; 1 if the checksum is right,
 * else 0. The bytes are decoded in either case. */
int far config_decode(unsigned char far *config)
{
    unsigned char far *p;
    unsigned char checksum = 0;
    register unsigned char count;

    p = config;
    count = ENCODED_BYTES;
    while (count--) {
        *p ^= ENCODE_MASK;
        *p -= count;
        checksum += *p++;
    }
    /* EXACT: with if and else */
    if (config[CHECKSUM_PLACE] == (checksum ^ ENCODE_MASK))
        return 1;
    else
        return 0;
}
