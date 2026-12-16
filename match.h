#pragma once

#include "devd.h"
#include "rules.h"

/* One device as the kernel described it, plus the rules that decide which
 * module devd tries to load for it. */

struct devd_attribute {
    char key[DEVD_KEY_MAX];
    char value[DEVD_VALUE_MAX];
};

struct devd_device {
    struct devd_attribute attributes[DEVD_ATTR_MAX];
    int                   count;
};

/* Parse the kernel's attribute blob: NUL-terminated key=value strings.
 * Returns 0, or -1 when the blob is malformed or does not fit. */
int devd_device_parse(struct devd_device* device, const char* text, size_t length);

const char* devd_device_value(const struct devd_device* device, const char* key);

/* Pick the highest-priority autoload module matching the device.  Returns 1
 * and stores it in `module` when one matches, 0 otherwise. */
int devd_match_device(const struct devd_rules* rules, const struct devd_device* device,
                      const struct devd_module** module);
