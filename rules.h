#pragma once

#include "devd.h"

/* The module manifests devd reads: one `module.yaml` per module, parsed with
 * the YAML subset in libastiautils.  A manifest declares what the module can
 * be loaded for:
 *
 *     name: nvme
 *     load: nvme.km
 *     autoload: true
 *     priority: 0
 *     depends:
 *       - blk
 *     match:
 *       - bus: pci
 *         class: 0x01
 *         subclass: 0x08
 *         prog-if: 0x02
 *
 * `match` entries are alternatives; omitted PCI fields are wildcards and
 * `modalias` is a glob that cannot be combined with structured fields. */

struct devd_match {
    char     module[DEVD_NAME_MAX];
    char     bus[16];
    int      has_vendor;
    int      has_device;
    int      has_class;
    int      has_subclass;
    int      has_prog_if;
    unsigned vendor;
    unsigned device;
    unsigned class_code;
    unsigned subclass;
    unsigned prog_if;
    char     modalias[DEVD_VALUE_MAX]; /* empty: structured match */
};

struct devd_module {
    char name[DEVD_NAME_MAX];
    char load[DEVD_LOAD_MAX];
    int  autoload;
    int  priority;
    char depends[DEVD_DEPENDS_MAX][DEVD_NAME_MAX];
    int  depends_count;
    char provides[DEVD_DEPENDS_MAX][DEVD_NAME_MAX];
    int  provides_count;
};

struct devd_rules {
    struct devd_module modules[DEVD_MODULE_MAX];
    int                module_count;
    struct devd_match  matches[DEVD_MATCH_MAX];
    int                match_count;
};

/* Parse one manifest.  `source` is the file name used in diagnostics and its
 * stem must equal the manifest's `name`.  Returns 0 or -1 with a diagnostic
 * in `error`. */
int devd_rules_parse(struct devd_rules* rules, const char* text, const char* source,
                     char* error, size_t error_size);

/* Read every `*.yaml` in `directory` into `rules`.  Returns 0 or -1. */
int devd_rules_load(struct devd_rules* rules, const char* directory, char* error,
                    size_t error_size);

const struct devd_module* devd_rules_module(const struct devd_rules* rules,
                                            const char*              name);
