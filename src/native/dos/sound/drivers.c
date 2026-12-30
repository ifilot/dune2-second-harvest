/* The driver files that have a host counterpart. The others are refused, as
 * DOS refuses a driver whose device is not there. */
#include "drivers.h"
#include "sbdig.h"
#include <strings.h>

const struct driver_command *driver_engine_find(const char *name)
{
    return strcasecmp(name, "SBDIG.ADV") == 0 ? sbdig_commands : 0;
}

bool callable_find(const char *name)
{
    return strcasecmp(name, "ALFX.DRV") == 0;
}
