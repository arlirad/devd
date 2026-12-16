#include "rules.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char valid[] = "name: nvme\n"
                            "load: nvme.km\n"
                            "autoload: true\n"
                            "priority: 7\n"
                            "depends:\n"
                            "  - blk\n"
                            "  - dma\n"
                            "match:\n"
                            "  - bus: pci\n"
                            "    class: 0x01\n"
                            "    subclass: 0x08\n"
                            "    prog-if: 0x02\n";

static int parse(struct devd_rules* rules, const char* text, const char* source) {
    char error[128];

    return devd_rules_parse(rules, text, source, error, sizeof error);
}

static void parses_a_manifest(void) {
    struct devd_rules rules = {0};

    assert(parse(&rules, valid, "nvme.yaml") == 0);
    assert(rules.module_count == 1);
    assert(rules.match_count == 1);

    const struct devd_module* nvme = devd_rules_module(&rules, "nvme");

    assert(nvme != NULL);
    assert(strcmp(nvme->load, "nvme.km") == 0);
    assert(nvme->autoload == 1);
    assert(nvme->priority == 7);
    assert(nvme->depends_count == 2);
    assert(strcmp(nvme->depends[1], "dma") == 0);
    assert(strcmp(rules.matches[0].module, "nvme") == 0);
    assert(strcmp(rules.matches[0].bus, "pci") == 0);
    assert(rules.matches[0].class_code == 1);
    assert(rules.matches[0].subclass == 8);
    assert(rules.matches[0].prog_if == 2);
}

static void applies_defaults(void) {
    struct devd_rules rules = {0};

    assert(parse(&rules, "name: ext4\nmatch:\n  - bus: platform\n", "ext4.yaml") == 0);

    const struct devd_module* ext4 = devd_rules_module(&rules, "ext4");

    assert(ext4 != NULL);
    assert(strcmp(ext4->load, "ext4.km") == 0);
    assert(ext4->autoload == 1);
    assert(ext4->priority == 0);
}

static void accepts_capabilities(void) {
    struct devd_rules rules = {0};

    assert(parse(&rules, "name: ext4\nautoload: false\nprovides:\n  - fs:ext4\n",
                 "ext4.yaml") == 0);
    assert(devd_rules_module(&rules, "ext4")->provides_count == 1);
    assert(strcmp(devd_rules_module(&rules, "ext4")->provides[0], "fs:ext4") == 0);
}

static void accepts_a_modalias_match(void) {
    struct devd_rules rules = {0};

    assert(parse(&rules,
                 "name: wifi\n"
                 "match:\n"
                 "  - modalias: 'pci:v00008086d000024FD*'\n",
                 "wifi.yaml") == 0);
    assert(strcmp(rules.matches[0].modalias, "pci:v00008086d000024FD*") == 0);
}

static void rejects_malformed_manifests(void) {
    struct devd_rules rules = {0};

    /* name must equal the file stem */
    rules = (struct devd_rules){0};
    assert(parse(&rules, valid, "other.yaml") == -1);

    /* unknown key */
    rules = (struct devd_rules){0};
    assert(parse(&rules, "name: a\ncolour: red\n", "a.yaml") == -1);

    /* autoload without match is refused, an explicit opt-out is not */
    rules = (struct devd_rules){0};
    assert(parse(&rules, "name: a\n", "a.yaml") == -1);
    assert(parse(&rules, "name: b\nautoload: false\n", "b.yaml") == 0);

    /* out-of-range id */
    rules = (struct devd_rules){0};
    assert(parse(&rules, "name: a\nmatch:\n  - bus: pci\n    class: 0x100\n", "a.yaml") ==
           -1);

    /* modalias combined with structured fields */
    rules = (struct devd_rules){0};
    assert(parse(&rules, "name: a\nmatch:\n  - modalias: 'pci:v*'\n    bus: pci\n",
                 "a.yaml") == -1);

    /* match must be a sequence */
    rules = (struct devd_rules){0};
    assert(parse(&rules, "name: a\nmatch: pci\n", "a.yaml") == -1);

    /* depends must be a sequence */
    rules = (struct devd_rules){0};
    assert(parse(&rules, "name: a\ndepends: blk\n", "a.yaml") == -1);

    /* duplicate module across manifests */
    rules = (struct devd_rules){0};
    assert(parse(&rules, valid, "nvme.yaml") == 0);
    assert(parse(&rules, valid, "nvme.yaml") == -1);

    /* autoload can be turned off explicitly */
    rules = (struct devd_rules){0};
    assert(parse(&rules, "name: a\nautoload: false\n", "a.yaml") == 0);
    assert(devd_rules_module(&rules, "a")->autoload == 0);
}

static void load_starts_from_a_clean_set(void) {
    char directory[] = "/tmp/astia-devd-rules-XXXXXX";

    assert(mkdtemp(directory) != NULL);

    char path[256];

    (void) snprintf(path, sizeof path, "%s/nvme.yaml", directory);

    FILE* stream = fopen(path, "w");

    assert(stream != NULL);
    fputs("name: nvme\nmatch:\n  - bus: pci\n", stream);
    fclose(stream);

    struct devd_rules rules;

    memset(&rules, 0xff, sizeof rules);

    char error[128];

    assert(devd_rules_load(&rules, directory, error, sizeof error) == 0);
    assert(rules.module_count == 1);
    assert(rules.match_count == 1);

    remove(path);
    rmdir(directory);
}

int main(void) {
    parses_a_manifest();
    applies_defaults();
    accepts_capabilities();
    accepts_a_modalias_match();
    rejects_malformed_manifests();
    load_starts_from_a_clean_set();

    printf("rules tests passed\n");

    return 0;
}
