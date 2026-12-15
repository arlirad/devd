#include "match.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

int devd_device_parse(struct devd_device* device, const char* text, size_t length) {
    if (device == NULL || (text == NULL && length != 0))
        return -1;

    memset(device, 0, sizeof *device);

    size_t consumed = 0;

    while (consumed < length) {
        const char* entry        = text + consumed;
        size_t      entry_length = 0;

        while (consumed + entry_length < length && entry[entry_length] != '\0')
            ++entry_length;

        if (consumed + entry_length == length)
            return -1; /* not NUL-terminated */

        if (entry_length != 0) {
            if (device->count == DEVD_ATTR_MAX)
                return -1;

            const char* equals = memchr(entry, '=', entry_length);

            if (equals == NULL || equals == entry)
                return -1;

            const size_t key_length   = (size_t) (equals - entry);
            const size_t value_length = entry_length - key_length - 1;

            if (key_length >= DEVD_KEY_MAX || value_length >= DEVD_VALUE_MAX)
                return -1;

            struct devd_attribute* attribute = &device->attributes[device->count];

            memcpy(attribute->key, entry, key_length);
            attribute->key[key_length] = '\0';

            memcpy(attribute->value, equals + 1, value_length);
            attribute->value[value_length] = '\0';

            ++device->count;
        }

        consumed += entry_length + 1;
    }

    return 0;
}

const char* devd_device_value(const struct devd_device* device, const char* key) {
    if (device == NULL || key == NULL)
        return NULL;

    for (int position = 0; position < device->count; ++position) {
        if (strcmp(device->attributes[position].key, key) == 0)
            return device->attributes[position].value;
    }

    return NULL;
}

static int parse_number(const char* text, unsigned* out) {
    if (text == NULL || *text == '\0')
        return -1;

    char* end = NULL;

    errno = 0;

    const unsigned long value = strtoul(text, &end, 0);

    if (errno != 0 || end == text || *end != '\0' || value > 0xfffffffful)
        return -1;

    *out = (unsigned) value;

    return 0;
}

/* Shell-style glob: '*' spans any run, '?' one character. */
static int glob(const char* pattern, const char* text) {
    while (*pattern != '\0') {
        if (*pattern == '*') {
            while (*pattern == '*')
                ++pattern;

            if (*pattern == '\0')
                return 1;

            for (const char* cursor = text; *cursor != '\0'; ++cursor) {
                if (glob(pattern, cursor))
                    return 1;
            }

            return glob(pattern, text + strlen(text));
        }

        if (*text == '\0')
            return 0;

        if (*pattern != '?' && *pattern != *text)
            return 0;

        ++pattern;
        ++text;
    }

    return *text == '\0';
}

static int matches(const struct devd_match* rule, const struct devd_device* device) {
    if (rule->modalias[0] != '\0') {
        const char* value = devd_device_value(device, "modalias");

        return value != NULL && glob(rule->modalias, value);
    }

    const char* bus = devd_device_value(device, "bus");

    if (bus == NULL || strcmp(bus, rule->bus) != 0)
        return 0;

    struct {
        int         present;
        const char* key;
        unsigned    expected;
    } fields[] = {
        {rule->has_vendor, "vendor", rule->vendor},
        {rule->has_device, "device", rule->device},
        {rule->has_class, "class", rule->class_code},
        {rule->has_subclass, "subclass", rule->subclass},
        {rule->has_prog_if, "prog-if", rule->prog_if},
    };

    for (size_t position = 0; position < sizeof fields / sizeof fields[0]; ++position) {
        if (!fields[position].present)
            continue;

        unsigned actual = 0;

        if (parse_number(devd_device_value(device, fields[position].key), &actual) < 0 ||
            actual != fields[position].expected)
            return 0;
    }

    return 1;
}

int devd_match_device(const struct devd_index* index, const struct devd_device* device,
                      const struct devd_module** module) {
    const struct devd_module* best          = NULL;
    int                       best_priority = 0;

    if (index == NULL || device == NULL)
        return 0;

    for (int position = 0; position < index->module_count; ++position) {
        const struct devd_module* candidate = &index->modules[position];

        if (!candidate->autoload)
            continue;

        for (int entry = 0; entry < index->match_count; ++entry) {
            const struct devd_match* rule = &index->matches[entry];

            if (strcmp(rule->module, candidate->name) != 0 || !matches(rule, device))
                continue;

            if (best == NULL || candidate->priority > best_priority) {
                best          = candidate;
                best_priority = candidate->priority;
            }

            break;
        }
    }

    if (module != NULL)
        *module = best;

    return best != NULL;
}
