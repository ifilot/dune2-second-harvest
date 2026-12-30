/* <ctype.h>. Borland's is... macros read the table _ctype at (c) + 1 and
 * give the masked byte, not 0 or 1; the dos_ routines must give the
 * same values. tolower and toupper are routines there too. */
#ifndef DOS_LOWER_CTYPE_H
#define DOS_LOWER_CTYPE_H

int isalnum(int c);
int isalpha(int c);
int isdigit(int c);
int islower(int c);
int isspace(int c);
int isupper(int c);
int tolower(int ch);
int toupper(int ch);

#endif
