#pragma once

/* Module loading for devd.
 *
 * The kernel tracks loaded images, and modopen() retries devices that were
 * waiting for a driver once an entrypoint returns.  devd only has to remember
 * what it already loaded so one device event does not run a module twice. */

/* Seed the loaded set from the kernel's published modules. */
void devd_module_seed(void);

/* Whether `name` (manifest name) or `load` (file name) is already loaded. */
int devd_module_is_loaded(const char* name, const char* load);

/* Load `directory`/`load`.  Returns 0 or a negative errno. */
int devd_module_load(const char* directory, const char* load);
