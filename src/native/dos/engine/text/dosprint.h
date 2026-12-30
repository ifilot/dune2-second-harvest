/* Host replacement of src/dune2/engine/text/dosprint.asm. */
#ifndef DUNE2_PORT_DOSPRINT_H
#define DUNE2_PORT_DOSPRINT_H

#include "../../dos.h"           /* dos_direct_console */

void dos_print(const char *message);

#endif
