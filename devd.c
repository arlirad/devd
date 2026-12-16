#include "match.h"
#include "module.h"
#include "netlink.h"
#include "rules.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* devd watches the kernel's device event stream and loads the module that
 * declares the device's identity.  Policy lives in the per-module YAML
 * manifests under /mod; this daemon only matches, loads dependencies and
 * calls modopen.  The kernel retries the device after the entrypoint returns,
 * so there is no bind request here. */

static const char* manifests_path = "/mod";
static const char* modules_path   = "/mod";

/* Created once the initial device snapshot has been replayed, so the service
 * manager can order units that need the device modules after this one. */
static const char* ready_path = "/run/devd.ready";

static const int dependency_depth_max = 4;

static int load_tree(const struct devd_rules* rules, const char* name, int depth) {
    const struct devd_module* module = devd_rules_module(rules, name);

    if (module == NULL || depth > dependency_depth_max)
        return -ENOENT;

    for (int position = 0; position < module->depends_count; ++position) {
        const struct devd_module* dependency =
            devd_rules_module(rules, module->depends[position]);

        if (dependency == NULL ||
            devd_module_is_loaded(dependency->name, dependency->load))
            continue;

        (void) load_tree(rules, dependency->name, depth + 1);
    }

    if (devd_module_is_loaded(module->name, module->load))
        return 0;

    fprintf(stderr, "devd: loading %s\n", module->load);

    return devd_module_load(modules_path, module->load);
}

static void handle_device(const struct devd_rules*  rules,
                          const struct devd_device* device) {
    const struct devd_module* module = NULL;

    if (!devd_match_device(rules, device, &module) || module == NULL)
        return;

    if (devd_module_is_loaded(module->name, module->load))
        return;

    const int result = load_tree(rules, module->name, 0);

    if (result < 0)
        fprintf(stderr, "devd: cannot load %s: %d\n", module->load, result);
}

static void handle_message(const struct devd_rules*   rules,
                           const struct devd_message* message) {
    struct devd_device device;

    if (devd_device_parse(&device, message->attributes, message->attributes_length) < 0) {
        fprintf(stderr, "devd: malformed device attributes\n");
        return;
    }

    handle_device(rules, &device);
}

int main(int argc, char** argv) {
    for (int position = 1; position < argc; ++position) {
        if (strcmp(argv[position], "-i") == 0 && position + 1 < argc)
            manifests_path = argv[++position];
        else if (strcmp(argv[position], "-m") == 0 && position + 1 < argc)
            modules_path = argv[++position];
        else {
            fprintf(stderr, "usage: devd [-i manifests] [-m modules]\n");
            return 1;
        }
    }

    struct devd_rules rules = {0};

    char error[128];

    if (devd_rules_load(&rules, manifests_path, error, sizeof error) < 0) {
        fprintf(stderr, "devd: %s: %s\n", manifests_path, error);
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

    int snapshot_done = 0;

    for (;;) {
        struct devd_message message;
        const int           received = devd_netlink_receive(descriptor, &message);

        if (received < 0) {
            fprintf(stderr, "devd: receive failed: %d\n", received);
            continue;
        }

        if (received == 0)
            continue;

        if (received == 2) {
            if (!snapshot_done) {
                snapshot_done = 1;

                const int ready = open(ready_path, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);

                if (ready < 0)
                    fprintf(stderr, "devd: cannot create %s: %d\n", ready_path, errno);
                else
                    (void) close(ready);
            }

            continue;
        }

        handle_message(&rules, &message);
    }
}
