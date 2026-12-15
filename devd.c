#include "index.h"
#include "match.h"
#include "module.h"
#include "netlink.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

/* devd watches the kernel's device event stream and loads the module that
 * declares the device's identity.  Policy lives in the per-module manifests
 * compiled into devd.index; this daemon only matches, loads dependencies and
 * calls modopen.  The kernel retries the device after the entrypoint returns,
 * so there is no bind request here. */

static const char* index_path   = "/mod/devd.index";
static const char* modules_path = "/mod";

static const int dependency_depth_max = 4;

static int load_tree(const struct devd_index* index, const char* name, int depth) {
    const struct devd_module* module = devd_index_module(index, name);

    if (module == NULL || depth > dependency_depth_max)
        return -ENOENT;

    for (int position = 0; position < module->depends_count; ++position) {
        const struct devd_module* dependency =
            devd_index_module(index, module->depends[position]);

        if (dependency == NULL ||
            devd_module_is_loaded(dependency->name, dependency->load))
            continue;

        (void) load_tree(index, dependency->name, depth + 1);
    }

    if (devd_module_is_loaded(module->name, module->load))
        return 0;

    fprintf(stderr, "devd: loading %s\n", module->load);

    return devd_module_load(modules_path, module->load);
}

static void handle_device(const struct devd_index*  index,
                          const struct devd_device* device) {
    const struct devd_module* module = NULL;

    if (!devd_match_device(index, device, &module) || module == NULL)
        return;

    if (devd_module_is_loaded(module->name, module->load))
        return;

    const int result = load_tree(index, module->name, 0);

    if (result < 0)
        fprintf(stderr, "devd: cannot load %s: %d\n", module->load, result);
}

static void handle_message(const struct devd_index*   index,
                           const struct devd_message* message) {
    struct devd_device device;

    if (devd_device_parse(&device, message->attributes, message->attributes_length) < 0) {
        fprintf(stderr, "devd: malformed device attributes\n");
        return;
    }

    handle_device(index, &device);
}

int main(int argc, char** argv) {
    for (int position = 1; position < argc; ++position) {
        if (strcmp(argv[position], "-i") == 0 && position + 1 < argc)
            index_path = argv[++position];
        else if (strcmp(argv[position], "-m") == 0 && position + 1 < argc)
            modules_path = argv[++position];
        else {
            fprintf(stderr, "usage: devd [-i index] [-m modules]\n");
            return 1;
        }
    }

    struct devd_index index;
    char              error[128];

    if (devd_index_load(&index, index_path, error, sizeof error) < 0) {
        fprintf(stderr, "devd: %s: %s\n", index_path, error);
        return 1;
    }

    devd_module_seed();

    const int descriptor = devd_netlink_open();

    if (descriptor < 0) {
        fprintf(stderr, "devd: cannot open netlink: %d\n", errno);
        return 1;
    }

    /* Subscribe before asking for the snapshot: events that arrive during
     * the dump are queued behind it and handled after the replay. */
    if (devd_netlink_snapshot(descriptor) < 0)
        fprintf(stderr, "devd: snapshot request failed\n");

    for (;;) {
        struct devd_message message;
        const int           received = devd_netlink_receive(descriptor, &message);

        if (received < 0) {
            fprintf(stderr, "devd: receive failed: %d\n", received);
            continue;
        }

        if (received == 0)
            continue;

        handle_message(&index, &message);
    }
}
