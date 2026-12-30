/* <stdarg.h>. Borland's macros walk the stack; the tool knows these
 * three calls and emits the host's va_start, va_arg and va_end. The
 * type of va_arg is emitted in its promoted form (int for the 16-bit
 * types) and converted. */
#ifndef DOS_LOWER_STDARG_H
#define DOS_LOWER_STDARG_H
#include "_lower.h"

typedef void far *va_list;

void __dos_va_start(va_list far *ap, void far *last);
void far *__dos_va_arg(va_list far *ap, unsigned size);
void __dos_va_end(va_list far *ap);

#define va_start(ap, parmN) __dos_va_start(&(ap), &(parmN))
#define va_arg(ap, type) (*(type far *)__dos_va_arg(&(ap), sizeof(type)))
#define va_end(ap) __dos_va_end(&(ap))

#endif
