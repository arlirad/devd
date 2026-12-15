#include "module.h"

#include <astia/api/syscalls.h>

#include "devd.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

static char loaded[DEVD_MODULE_MAX][DEVD_NAME_MAX];
static int  loaded_count;

static void remember(const char* name) {
    if (name == NULL || name[0] == '\0' || loaded_count == DEVD_MODULE_MAX)
        return;

    for (int position = 0; position < loaded_count; ++position) {
        if (strcmp(loaded[position], name) == 0)
            return;
    }

    (void) snprintf(loaded[loaded_count], DEVD_NAME_MAX, "%s", name);
    ++loaded_count;
}

/* The kernel names a module after its file, so nvme.km is "nvme". */
static const char* load_stem(const char* load) {
    static char buffer[DEVD_LOAD_MAX];

    (void) snprintf(buffer, sizeof buffer, "%s", load);

    char* dot = strrchr(buffer, '.');

    if (dot != NULL)
        *dot = '\0';

    return buffer;
}

void devd_module_seed(void) {
    astia_module_record    records[DEVD_MODULE_MAX];
    astia_module_list_info info;

    memset(&info, 0, sizeof info);

    if (astia_modls(records, DEVD_MODULE_MAX, &info) < 0)
        return;

    for (uint32_t position = 0; position < info.count && position < DEVD_MODULE_MAX;
         ++position)
        remember(records[position].name);
}

int devd_module_is_loaded(const char* name, const char* load) {
    if (name != NULL) {
        for (int position = 0; position < loaded_count; ++position) {
            if (strcmp(loaded[position], name) == 0)
                return 1;
        }
    }

    if (load != NULL) {
        const char* stem = load_stem(load);

        for (int position = 0; position < loaded_count; ++position) {
            if (strcmp(loaded[position], stem) == 0)
                return 1;
        }
    }

    return 0;
}

int devd_module_load(const char* directory, const char* load) {
    char path[DEVD_LOAD_MAX + DEVD_NAME_MAX];

    if (directory == NULL || load == NULL)
        return -EINVAL;

    if (snprintf(path, sizeof path, "%s/%s", directory, load) >= (int) sizeof path)
        return -ENAMETOOLONG;

    astia_module_id id;

    memset(&id, 0, sizeof id);

    const long result = astia_modopen(path, 0, &id);

    if (result < 0)
        return (int) result;

    remember(load_stem(load));

    return 0;
}
