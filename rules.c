#include "rules.h"

#include <astia/utils/yaml.h>

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEVD_MANIFEST_MAX (64 * 1024)

static int fail(char* error, size_t size, const char* source, const char* what) {
    if (error != NULL && size != 0) {
        if (source != NULL)
            (void) snprintf(error, size, "%s: %s", source, what);
        else
            (void) snprintf(error, size, "%s", what);
    }

    return -1;
}

static int copy_text(char* destination, size_t capacity, const char* source) {
    const size_t length = source != NULL ? strlen(source) : 0;

    if (length == 0 || length >= capacity)
        return -1;

    memcpy(destination, source, length + 1);

    return 0;
}

static int parse_unsigned(const char* text, unsigned long maximum, unsigned long* out) {
    if (text == NULL || *text == '\0')
        return -1;

    char* end = NULL;

    errno = 0;

    const int base = text[0] == '0' && (text[1] == 'x' || text[1] == 'X') ? 16 : 10;

    const unsigned long value = strtoul(text, &end, base);

    if (errno != 0 || end == text || *end != '\0' || value > maximum)
        return -1;

    *out = value;

    return 0;
}

static int parse_priority(const char* text, int* out) {
    if (text == NULL || *text == '\0')
        return -1;

    char* end = NULL;

    errno = 0;

    const long value = strtol(text, &end, 10);

    if (errno != 0 || end == text || *end != '\0' || value < -1000 || value > 1000)
        return -1;

    *out = (int) value;

    return 0;
}

static int parse_bool(const char* text, int* out) {
    if (text == NULL)
        return -1;

    if (strcmp(text, "true") == 0) {
        *out = 1;
        return 0;
    }

    if (strcmp(text, "false") == 0) {
        *out = 0;
        return 0;
    }

    return -1;
}

/* Scalar text of a node, or NULL when it is not a scalar. */
static const char* scalar(const struct yaml_value* value) {
    if (value == NULL || yaml_type_of(value) != YAML_SCALAR)
        return NULL;

    return yaml_scalar(value);
}

/* `path/to/nvme.yaml` -> `nvme`; the manifest name must equal it. */
static int manifest_stem(const char* source, char* out, size_t capacity) {
    const char*  slash  = strrchr(source, '/');
    const char*  name   = slash != NULL ? slash + 1 : source;
    const size_t length = strlen(name);

    if (length <= 5 || strcmp(name + length - 5, ".yaml") != 0)
        return -1;

    const size_t stem = length - 5;

    if (stem >= capacity)
        return -1;

    memcpy(out, name, stem);
    out[stem] = '\0';

    return 0;
}

static int append_match(struct devd_rules* rules, const char* module,
                        const struct yaml_value* value, const char* source, char* error,
                        size_t error_size) {
    if (yaml_type_of(value) != YAML_MAPPING)
        return fail(error, error_size, source, "match entry must be a mapping");

    if (rules->match_count >= DEVD_MATCH_MAX)
        return fail(error, error_size, source, "too many match entries");

    struct devd_match record;

    memset(&record, 0, sizeof record);

    if (copy_text(record.module, sizeof record.module, module) < 0)
        return fail(error, error_size, source, "invalid module name");

    int has_bus      = 0;
    int has_modalias = 0;
    int structured   = 0;

    for (const struct yaml_value* entry = yaml_mapping_first(value); entry != NULL;
         entry                          = yaml_next(entry)) {
        const char* key  = yaml_key(entry);
        const char* text = scalar(entry);

        if (key == NULL || text == NULL)
            return fail(error, error_size, source, "match values must be scalars");

        unsigned long number = 0;

        if (strcmp(key, "bus") == 0) {
            if (copy_text(record.bus, sizeof record.bus, text) < 0)
                return fail(error, error_size, source, "invalid bus");

            has_bus = 1;
        }
        else if (strcmp(key, "modalias") == 0) {
            if (copy_text(record.modalias, sizeof record.modalias, text) < 0)
                return fail(error, error_size, source, "invalid modalias");

            has_modalias = 1;
        }
        else if (strcmp(key, "vendor") == 0) {
            if (parse_unsigned(text, 0xffff, &number) < 0)
                return fail(error, error_size, source, "invalid vendor");

            record.vendor     = (unsigned) number;
            record.has_vendor = 1;
        }
        else if (strcmp(key, "device") == 0) {
            if (parse_unsigned(text, 0xffff, &number) < 0)
                return fail(error, error_size, source, "invalid device");

            record.device     = (unsigned) number;
            record.has_device = 1;
        }
        else if (strcmp(key, "class") == 0) {
            if (parse_unsigned(text, 0xff, &number) < 0)
                return fail(error, error_size, source, "invalid class");

            record.class_code = (unsigned) number;
            record.has_class  = 1;
        }
        else if (strcmp(key, "subclass") == 0) {
            if (parse_unsigned(text, 0xff, &number) < 0)
                return fail(error, error_size, source, "invalid subclass");

            record.subclass     = (unsigned) number;
            record.has_subclass = 1;
        }
        else if (strcmp(key, "prog-if") == 0) {
            if (parse_unsigned(text, 0xff, &number) < 0)
                return fail(error, error_size, source, "invalid prog-if");

            record.prog_if     = (unsigned) number;
            record.has_prog_if = 1;
        }
        else
            return fail(error, error_size, source, "unknown match key");
    }

    structured = has_bus || record.has_vendor || record.has_device || record.has_class ||
                 record.has_subclass || record.has_prog_if;

    if (has_modalias && structured)
        return fail(error, error_size, source,
                    "modalias cannot be combined with structured fields");

    if (!has_modalias && !has_bus)
        return fail(error, error_size, source, "match entry needs bus or modalias");

    rules->matches[rules->match_count++] = record;

    return 0;
}

static int append_module(struct devd_rules* rules, const struct yaml_value* root,
                         const char* source, char* error, size_t error_size) {
    char stem[DEVD_NAME_MAX];

    if (manifest_stem(source, stem, sizeof stem) < 0)
        return fail(error, error_size, source, "manifest name must end in .yaml");

    struct devd_module record;

    memset(&record, 0, sizeof record);

    record.autoload = 1;

    (void) snprintf(record.load, sizeof record.load, "%s.km", stem);

    int has_name = 0;

    const int matches_before = rules->match_count;

    const struct yaml_value* match = NULL;

    for (const struct yaml_value* entry = yaml_mapping_first(root); entry != NULL;
         entry                          = yaml_next(entry)) {
        const char* key  = yaml_key(entry);
        const char* text = scalar(entry);

        if (key == NULL)
            return fail(error, error_size, source, "empty manifest key");

        if (strcmp(key, "match") == 0) {
            if (yaml_type_of(entry) != YAML_SEQUENCE)
                return fail(error, error_size, source, "match must be a sequence");

            match = entry;
        }
        else if (strcmp(key, "provides") == 0) {
            if (yaml_type_of(entry) != YAML_SEQUENCE)
                return fail(error, error_size, source, "provides must be a sequence");

            for (size_t position = 0; position < yaml_sequence_count(entry);
                 ++position) {
                const char* capability = scalar(yaml_sequence_at(entry, position));

                if (record.provides_count == DEVD_DEPENDS_MAX)
                    return fail(error, error_size, source, "too many capabilities");

                if (copy_text(record.provides[record.provides_count], DEVD_NAME_MAX,
                              capability) < 0)
                    return fail(error, error_size, source, "invalid capability");

                ++record.provides_count;
            }
        }
        else if (strcmp(key, "depends") == 0) {
            if (yaml_type_of(entry) != YAML_SEQUENCE)
                return fail(error, error_size, source, "depends must be a sequence");

            for (size_t position = 0; position < yaml_sequence_count(entry); ++position) {
                const char* dependency = scalar(yaml_sequence_at(entry, position));

                if (record.depends_count == DEVD_DEPENDS_MAX)
                    return fail(error, error_size, source, "too many dependencies");

                if (copy_text(record.depends[record.depends_count], DEVD_NAME_MAX,
                              dependency) < 0)
                    return fail(error, error_size, source, "invalid dependency");

                ++record.depends_count;
            }
        }
        else if (strcmp(key, "provides") == 0) {
            /* Shared module metadata for consumers that resolve devices by
             * provided facility; devd only matches and loads. */
            if (yaml_type_of(entry) != YAML_SEQUENCE)
                return fail(error, error_size, source, "provides must be a sequence");
        }
        else if (text == NULL)
            return fail(error, error_size, source, "manifest values must be scalars");
        else if (strcmp(key, "name") == 0) {
            if (copy_text(record.name, sizeof record.name, text) < 0)
                return fail(error, error_size, source, "invalid module name");

            has_name = 1;
        }
        else if (strcmp(key, "load") == 0) {
            if (copy_text(record.load, sizeof record.load, text) < 0)
                return fail(error, error_size, source, "invalid load file");
        }
        else if (strcmp(key, "autoload") == 0) {
            if (parse_bool(text, &record.autoload) < 0)
                return fail(error, error_size, source, "autoload must be true or false");
        }
        else if (strcmp(key, "priority") == 0) {
            if (parse_priority(text, &record.priority) < 0)
                return fail(error, error_size, source, "invalid priority");
        }
        else
            return fail(error, error_size, source, "unknown manifest key");
    }

    if (!has_name)
        return fail(error, error_size, source, "manifest needs a name");

    if (strcmp(record.name, stem) != 0)
        return fail(error, error_size, source, "name must equal the manifest file stem");

    if (devd_rules_module(rules, record.name) != NULL)
        return fail(error, error_size, source, "duplicate module");

    if (rules->module_count >= DEVD_MODULE_MAX)
        return fail(error, error_size, source, "too many modules");

    rules->modules[rules->module_count++] = record;

    if (match != NULL) {
        for (size_t position = 0; position < yaml_sequence_count(match); ++position) {
            if (append_match(rules, record.name, yaml_sequence_at(match, position),
                             source, error, error_size) < 0)
                return -1;
        }
    }

    if (record.autoload && rules->match_count == matches_before)
        return fail(error, error_size, source, "autoload modules need a match entry");

    return 0;
}

const struct devd_module* devd_rules_module(const struct devd_rules* rules,
                                            const char*              name) {
    if (rules == NULL || name == NULL)
        return NULL;

    for (int position = 0; position < rules->module_count; ++position) {
        if (strcmp(rules->modules[position].name, name) == 0)
            return &rules->modules[position];
    }

    return NULL;
}

int devd_rules_parse(struct devd_rules* rules, const char* text, const char* source,
                     char* error, size_t error_size) {
    if (rules == NULL || text == NULL || source == NULL)
        return fail(error, error_size, NULL, "invalid arguments");

    struct yaml_document document;

    char detail[128];

    if (yaml_parse(text, strlen(text), &document, detail, sizeof detail) != 0)
        return fail(error, error_size, source, detail);

    const struct yaml_value* root = yaml_root(&document);

    if (root == NULL || yaml_type_of(root) != YAML_MAPPING) {
        yaml_document_free(&document);

        return fail(error, error_size, source, "manifest must be a mapping");
    }

    const int result = append_module(rules, root, source, error, error_size);

    yaml_document_free(&document);

    return result;
}

int devd_rules_load(struct devd_rules* rules, const char* directory, char* error,
                    size_t error_size) {
    if (rules == NULL || directory == NULL)
        return fail(error, error_size, NULL, "invalid arguments");

    memset(rules, 0, sizeof *rules);

    DIR* handle = opendir(directory);

    if (handle == NULL)
        return fail(error, error_size, directory, "cannot open the module directory");

    static char text[DEVD_MANIFEST_MAX];

    int result = 0;

    struct dirent* entry = NULL;

    while ((entry = readdir(handle)) != NULL) {
        const size_t length = strlen(entry->d_name);

        if (length <= 5 || strcmp(entry->d_name + length - 5, ".yaml") != 0)
            continue;

        char path[512];

        if (snprintf(path, sizeof path, "%s/%s", directory, entry->d_name) >=
            (int) sizeof path) {
            result = fail(error, error_size, entry->d_name, "path too long");

            break;
        }

        FILE* stream = fopen(path, "rb");

        if (stream == NULL) {
            result = fail(error, error_size, entry->d_name, "cannot open the manifest");

            break;
        }

        const size_t read   = fread(text, 1, sizeof text - 1, stream);
        const int    failed = ferror(stream);

        (void) fclose(stream);

        if (failed) {
            result = fail(error, error_size, entry->d_name, "cannot read the manifest");

            break;
        }

        text[read] = '\0';

        if (devd_rules_parse(rules, text, entry->d_name, error, error_size) != 0) {
            result = -1;

            break;
        }
    }

    (void) closedir(handle);

    return result;
}
