// The patches that are built in, one each way between v1.0 and v1.07: a folder
// of either version gives both. DUNE2_V107_PATCH=OFF leaves the one that makes
// v1.07 out, DUNE2_V100_PATCH=OFF the one that makes v1.0, and with each the
// bytes of the game that it carries (docs/launcher.md). That
// version then needs a folder of its own.
#include "store.h"

#ifdef DUNE2_V107_PATCH
static const uint8_t v100_v107[] = {
#include "v100-v107.inc"
};
#endif
#ifdef DUNE2_V100_PATCH
static const uint8_t v107_v100[] = {
#include "v107-v100.inc"
};
#endif

const StorePatch store_patches[] = {
#ifdef DUNE2_V107_PATCH
    {"v1.0 to v1.07", v100_v107, sizeof v100_v107, FILES_V100, FILES_V107},
#endif
#ifdef DUNE2_V100_PATCH
    {"v1.07 to v1.0", v107_v100, sizeof v107_v100, FILES_V107, FILES_V100},
#endif
    {NULL, NULL, 0, FILES_V100, FILES_V100}};
const int store_patch_count = (int)(sizeof store_patches / sizeof *store_patches) - 1;
