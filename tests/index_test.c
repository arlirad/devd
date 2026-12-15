#include "index.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void parses_a_generated_index(void) {
    static const char text[] =
        "# astia devd index v1\n"
        "module name=nvme load=nvme.km autoload=1 priority=7 depends=blk,dma\n"
        "match name=nvme bus=pci class=0x01 subclass=0x08 prog-if=0x02\n"
        "module name=ext4 load=ext4.km autoload=0 priority=0 depends=\n";

    struct devd_index index;
    char              error[128];

    assert(devd_index_parse(&index, text, error, sizeof error) == 0);
    assert(index.module_count == 2);
    assert(index.match_count == 1);

    const struct devd_module* nvme = devd_index_module(&index, "nvme");
    assert(nvme != NULL);
    assert(strcmp(nvme->load, "nvme.km") == 0);
    assert(nvme->autoload == 1);
    assert(nvme->priority == 7);
    assert(nvme->depends_count == 2);
    assert(strcmp(nvme->depends[1], "dma") == 0);
    assert(strcmp(index.matches[0].module, "nvme") == 0);
    assert(strcmp(index.matches[0].bus, "pci") == 0);
    assert(index.matches[0].class_code == 1);
    assert(index.matches[0].subclass == 8);
    assert(index.matches[0].prog_if == 2);
}

static void accepts_a_forward_match_reference(void) {
    static const char text[] =
        "match name=usb bus=pci class=0x0c\n"
        "module name=usb load=usb.km autoload=1 priority=0 depends=\n";

    struct devd_index index;
    char              error[128];

    assert(devd_index_parse(&index, text, error, sizeof error) == 0);
    assert(index.match_count == 1);
}

static void accepts_a_modalias_match(void) {
    static const char text[] =
        "module name=wifi load=wifi.km autoload=1 priority=0 depends=\n"
        "match name=wifi modalias=pci:v00008086d000024FD*\n";

    struct devd_index index;
    char              error[128];

    assert(devd_index_parse(&index, text, error, sizeof error) == 0);
    assert(strcmp(index.matches[0].modalias, "pci:v00008086d000024FD*") == 0);
}

static void rejects_malformed_input(void) {
    struct devd_index index;
    char              error[128];

    /* unknown key */
    assert(devd_index_parse(&index,
                            "module name=a load=a.km autoload=1 priority=0 "
                            "colour=red\n",
                            error, sizeof error) == -1);

    /* duplicate module */
    assert(devd_index_parse(&index,
                            "module name=a load=a.km autoload=1 priority=0 depends=\n"
                            "module name=a load=b.km autoload=0 priority=0 depends=\n",
                            error, sizeof error) == -1);

    /* out-of-range id */
    assert(devd_index_parse(&index,
                            "module name=a load=a.km autoload=1 priority=0 depends=\n"
                            "match name=a bus=pci class=0x100\n",
                            error, sizeof error) == -1);

    /* match without a module */
    assert(devd_index_parse(&index, "match name=ghost bus=pci\n", error, sizeof error) ==
           -1);

    /* modalias combined with structured fields */
    assert(devd_index_parse(&index,
                            "module name=a load=a.km autoload=1 priority=0 depends=\n"
                            "match name=a modalias=pci:v* bus=pci\n",
                            error, sizeof error) == -1);

    /* missing required module field */
    assert(devd_index_parse(&index, "module name=a load=a.km\n", error, sizeof error) ==
           -1);

    /* unknown record */
    assert(devd_index_parse(&index, "device name=a\n", error, sizeof error) == -1);

    assert(error[0] != '\0');
}

int main(void) {
    parses_a_generated_index();
    accepts_a_forward_match_reference();
    accepts_a_modalias_match();
    rejects_malformed_input();

    printf("index tests passed\n");

    return 0;
}
