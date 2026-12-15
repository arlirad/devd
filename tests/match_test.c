#include "match.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static struct devd_index load(const char* text) {
    struct devd_index index;
    char              error[128];

    if (devd_index_parse(&index, text, error, sizeof error) != 0) {
        fprintf(stderr, "index: %s\n", error);
        assert(0);
    }

    return index;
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
    static const char index_text[] =
        "module name=nvme load=nvme.km autoload=1 priority=0 depends=\n"
        "match name=nvme bus=pci class=0x01 subclass=0x08\n"
        "module name=rtl8139 load=rtl8139.km autoload=1 priority=0 depends=\n"
        "match name=rtl8139 bus=pci vendor=0x10ec device=0x8139\n";

    const struct devd_index   index  = load(index_text);
    struct devd_device        device = {0};
    const struct devd_module* module = NULL;

    static const char nvme[] = "bus=pci\0class=0x01\0subclass=0x08\0prog-if=0x02";

    assert(devd_device_parse(&device, nvme, sizeof nvme) == 0);
    assert(devd_match_device(&index, &device, &module) == 1);
    assert(strcmp(module->name, "nvme") == 0);

    static const char rtl[] = "bus=pci\0vendor=0x10ec\0device=0x8139";

    assert(devd_device_parse(&device, rtl, sizeof rtl) == 0);
    assert(devd_match_device(&index, &device, &module) == 1);
    assert(strcmp(module->name, "rtl8139") == 0);

    /* a missing field is a wildcard in the rule, not in the device */
    static const char unknown[] = "bus=pci\0class=0x02";

    assert(devd_device_parse(&device, unknown, sizeof unknown) == 0);
    assert(devd_match_device(&index, &device, &module) == 0);
    assert(module == NULL);
}

static void matches_modalias_globs(void) {
    static const char index_text[] =
        "module name=wifi load=wifi.km autoload=1 priority=0 depends=\n"
        "match name=wifi modalias=pci:v00008086d000024FD*\n";

    const struct devd_index   index  = load(index_text);
    struct devd_device        device = {0};
    const struct devd_module* module = NULL;

    static const char hit[]  = "bus=pci\0modalias=pci:v00008086d000024FDsv00000000";
    static const char miss[] = "bus=pci\0modalias=pci:v000010ECD00008139";

    assert(devd_device_parse(&device, hit, sizeof hit) == 0);
    assert(devd_match_device(&index, &device, &module) == 1);
    assert(strcmp(module->name, "wifi") == 0);

    assert(devd_device_parse(&device, miss, sizeof miss) == 0);
    assert(devd_match_device(&index, &device, &module) == 0);
}

static void highest_priority_wins(void) {
    static const char index_text[] =
        "module name=generic load=generic.km autoload=1 priority=0 depends=\n"
        "match name=generic bus=pci\n"
        "module name=special load=special.km autoload=1 priority=10 depends=\n"
        "match name=special bus=pci class=0x01\n"
        "module name=silent load=silent.km autoload=0 priority=99 depends=\n"
        "match name=silent bus=pci\n";

    const struct devd_index   index  = load(index_text);
    struct devd_device        device = {0};
    const struct devd_module* module = NULL;

    static const char storage[] = "bus=pci\0class=0x01";
    static const char other[]   = "bus=pci\0class=0x02";

    assert(devd_device_parse(&device, storage, sizeof storage) == 0);
    assert(devd_match_device(&index, &device, &module) == 1);
    assert(strcmp(module->name, "special") == 0);

    /* autoload=0 is never picked, even with the highest priority */
    assert(devd_device_parse(&device, other, sizeof other) == 0);
    assert(devd_match_device(&index, &device, &module) == 1);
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
