#include "match.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void add(struct devd_rules* rules, const char* source, const char* text) {
    char error[128];

    if (devd_rules_parse(rules, text, source, error, sizeof error) != 0) {
        fprintf(stderr, "%s: %s\n", source, error);
        assert(0);
    }
}

static struct devd_rules load(const char* source, const char* text) {
    struct devd_rules rules;

    memset(&rules, 0, sizeof rules);
    add(&rules, source, text);

    return rules;
}

static void parses_attribute_blob(void) {
    struct devd_device device;

    static const char text[] = "bus=pci\0vendor=0x8086\0path=pci0/0000:00:1b.0";

    assert(devd_device_parse(&device, text, sizeof text) == 0);
    assert(device.count == 3);
    assert(strcmp(devd_device_value(&device, "bus"), "pci") == 0);
    assert(strcmp(devd_device_value(&device, "vendor"), "0x8086") == 0);
    assert(devd_device_value(&device, "class") == NULL);
}

static void rejects_malformed_attribute_blob(void) {
    struct devd_device device;

    /* not NUL-terminated */
    assert(devd_device_parse(&device, "bus=pci", 7) == -1);

    /* no '=' */
    assert(devd_device_parse(&device, "bus\0", 4) == -1);

    /* empty key */
    assert(devd_device_parse(&device, "=pci\0", 5) == -1);
}

static void matches_structured_rules(void) {
    struct devd_rules rules;

    memset(&rules, 0, sizeof rules);

    add(&rules, "nvme.yaml",
        "name: nvme\n"
        "match:\n"
        "  - bus: pci\n"
        "    class: 0x01\n"
        "    subclass: 0x08\n");
    add(&rules, "rtl8139.yaml",
        "name: rtl8139\n"
        "match:\n"
        "  - bus: pci\n"
        "    vendor: 0x10ec\n"
        "    device: 0x8139\n");

    struct devd_device        device = {0};
    const struct devd_module* module = NULL;

    static const char nvme[] = "bus=pci\0class=0x01\0subclass=0x08\0prog-if=0x02";

    assert(devd_device_parse(&device, nvme, sizeof nvme) == 0);
    assert(devd_match_device(&rules, &device, &module) == 1);
    assert(strcmp(module->name, "nvme") == 0);

    static const char rtl[] = "bus=pci\0vendor=0x10ec\0device=0x8139";

    assert(devd_device_parse(&device, rtl, sizeof rtl) == 0);
    assert(devd_match_device(&rules, &device, &module) == 1);
    assert(strcmp(module->name, "rtl8139") == 0);

    /* a missing field is a wildcard in the rule, not in the device */
    static const char unknown[] = "bus=pci\0class=0x02";

    assert(devd_device_parse(&device, unknown, sizeof unknown) == 0);
    assert(devd_match_device(&rules, &device, &module) == 0);
    assert(module == NULL);
}

static void matches_modalias_globs(void) {
    const struct devd_rules rules =
        load("wifi.yaml", "name: wifi\n"
                          "match:\n"
                          "  - modalias: 'pci:v00008086d000024FD*'\n");

    struct devd_device        device = {0};
    const struct devd_module* module = NULL;

    static const char hit[]  = "bus=pci\0modalias=pci:v00008086d000024FDsv00000000";
    static const char miss[] = "bus=pci\0modalias=pci:v000010ECD00008139";

    assert(devd_device_parse(&device, hit, sizeof hit) == 0);
    assert(devd_match_device(&rules, &device, &module) == 1);
    assert(strcmp(module->name, "wifi") == 0);

    assert(devd_device_parse(&device, miss, sizeof miss) == 0);
    assert(devd_match_device(&rules, &device, &module) == 0);
}

static void highest_priority_wins(void) {
    struct devd_rules rules;

    memset(&rules, 0, sizeof rules);

    add(&rules, "generic.yaml",
        "name: generic\n"
        "match:\n"
        "  - bus: pci\n");
    add(&rules, "special.yaml",
        "name: special\n"
        "priority: 10\n"
        "match:\n"
        "  - bus: pci\n"
        "    class: 0x01\n");
    add(&rules, "silent.yaml",
        "name: silent\n"
        "autoload: false\n"
        "priority: 99\n"
        "match:\n"
        "  - bus: pci\n");

    struct devd_device        device = {0};
    const struct devd_module* module = NULL;

    static const char storage[] = "bus=pci\0class=0x01";
    static const char other[]   = "bus=pci\0class=0x02";

    assert(devd_device_parse(&device, storage, sizeof storage) == 0);
    assert(devd_match_device(&rules, &device, &module) == 1);
    assert(strcmp(module->name, "special") == 0);

    /* autoload=0 is never picked, even with the highest priority */
    assert(devd_device_parse(&device, other, sizeof other) == 0);
    assert(devd_match_device(&rules, &device, &module) == 1);
    assert(strcmp(module->name, "generic") == 0);
}

int main(void) {
    parses_attribute_blob();
    rejects_malformed_attribute_blob();
    matches_structured_rules();
    matches_modalias_globs();
    highest_priority_wins();

    printf("match tests passed\n");

    return 0;
}
