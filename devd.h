#pragma once

#include <stddef.h>

/* Shared bounds for the module manifests and the device attribute parser.  These
 * are what one image can describe, not what the daemon allocates per device. */
enum {
    DEVD_NAME_MAX    = 64,
    DEVD_LOAD_MAX    = 96,
    DEVD_VALUE_MAX   = 96,
    DEVD_KEY_MAX     = 16,
    DEVD_ATTR_MAX    = 16,
    DEVD_MODULE_MAX  = 32,
    DEVD_MATCH_MAX   = 128,
    DEVD_DEPENDS_MAX = 8,
};
