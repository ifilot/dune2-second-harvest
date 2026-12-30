#!/usr/bin/env python3
"""game/scenload.c, lines 233..237: the coordinate text of a C... key of [MAP]
ends in a byte of the far pointer `key`.  The original lines and the
replacement, both compiled by Borland C++ (DOSBox), for every value of that
byte."""
import contextlib
import io
import sys

from inline_borland import compare, in_table, lines

NEW = '        field.coord[2] = field.coord[3] = 0;\n'

PROGRAM = r'''#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dos.h>
typedef char far *Text;
static void run(Text token, unsigned segment)
{
    union {
        Text key;
        char coord[4];
    } field;
    field.key = MK_FP(segment, 0x3456);
@BODY@    printf("%02x %d\n", segment & 0xff, atoi(field.coord));
}
int main(void)
{
    static char *tokens[] = {"C00012034", "C000 7", "C000-3", "C0001x", "C000  "};
    int byte, i;
    for (byte = 0; byte < 256; byte++)
        for (i = 0; i < 5; i++)
            run((Text)tokens[i], 0x5600 + byte);
    return 0;
}
'''


def main():
    in_table(NEW)
    original = lines('game/scenload.c', 233, 233) + lines('game/scenload.c', 236, 236)
    # the replacement is that of line 236 alone; line 233 stays
    replacement = lines('game/scenload.c', 233, 233) + NEW
    bytes_outside_digits = [b for b in range(256) if not 0x30 <= b <= 0x39]
    program = PROGRAM.replace('for (byte = 0; byte < 256; byte++)',
                              'for (byte = 0; byte < 256; byte++) if (byte < 0x30 || byte > 0x39)')
    ok = compare('scenload.c:236, the byte not a digit (%d values)' % len(bytes_outside_digits),
                 program, original, replacement, replacement.replace('coord[2] = field', 'coord[1] = field'),
                 '-ml -y')
    digits = PROGRAM.replace('for (byte = 0; byte < 256; byte++)', 'for (byte = 0x30; byte <= 0x39; byte++)')
    # For the digits the two must differ.  compare() then prints "DIFFERENT, FAIL"
    # and returns False; that is the expected outcome here, so hold its output back.
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        differs = not compare('digits', digits, original, replacement, replacement, '-ml -y')
    differs = differs and 'DIFFERENT' in out.getvalue()
    print('  digits 30h..39h: the original gives another number than the replacement, as expected: %s'
          % ('yes' if differs else 'NO, FAIL'))
    sys.exit(0 if ok and differs else 1)


if __name__ == '__main__':
    main()
