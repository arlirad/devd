#include "index.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEVD_LINE_MAX 512
#define DEVD_INDEX_MAX (64 * 1024)

struct token {
    const char* text;
    size_t      length;
};

static int fail(char* error, size_t size, int line, const char* what) {
    if (error != NULL && size != 0) {
        if (line > 0)
            (void) snprintf(error, size, "line %d: %s", line, what);
        else
            (void) snprintf(error, size, "%s", what);
    }

    return -1;
}

/* One whitespace-separated token; returns 0 at the end of the line. */
static int next_token(const char** cursor, struct token* out) {
    const char* text = *cursor;

    while (*text == ' ' || *text == '\t')
        ++text;

    if (*text == '\0') {
        *cursor = text;

        return 0;
    }

    const char* end = text;

    while (*end != '\0' && *end != ' ' && *end != '\t')
        ++end;

    out->text   = text;
    out->length = (size_t) (end - text);
    *cursor     = end;

    return 1;
}

static int token_is(const struct token* token, const char* text) {
    const size_t length = strlen(text);

    return token->length == length && memcmp(token->text, text, length) == 0;
}

/* Split key=value.  Returns the key length or -1. */
static int token_key(const struct token* token, const char** value, size_t* length) {
    const char* equals = memchr(token->text, '=', token->length);

    if (equals == NULL || equals == token->text)
        return -1;

    *value  = equals + 1;
    *length = token->length - (size_t) (equals + 1 - token->text);

    return (int) (equals - token->text);
}

static int key_is(const struct token* token, int key_length, const char* text) {
    const size_t length = strlen(text);

    return key_length == (int) length && memcmp(token->text, text, length) == 0;
}

static int copy_text(char* destination, size_t capacity, const char* source,
                     size_t length) {
    if (length == 0 || length >= capacity)
        return -1;

    memcpy(destination, source, length);
    destination[length] = '\0';

    return 0;
}

static int parse_unsigned(const char* text, size_t length, unsigned long maximum,
                          unsigned long* out) {
    char buffer[24];

    if (length == 0 || length >= sizeof buffer)
        return -1;

    memcpy(buffer, text, length);
    buffer[length] = '\0';

    char* end = NULL;

    errno = 0;

    const int base =
        length > 1 && buffer[0] == '0' && (buffer[1] == 'x' || buffer[1] == 'X') ? 16
                                                                                 : 10;

    const unsigned long value = strtoul(buffer, &end, base);

    if (errno != 0 || end == buffer || *end != '\0' || value > maximum)
        return -1;

    *out = value;

    return 0;
}

static int parse_priority(const char* text, size_t length, int* out) {
    char buffer[16];

    if (length == 0 || length >= sizeof buffer)
        return -1;

    memcpy(buffer, text, length);
    buffer[length] = '\0';

    char* end = NULL;

    errno = 0;

    const long value = strtol(buffer, &end, 10);

    if (errno != 0 || end == buffer || *end != '\0' || value < -1000 || value > 1000)
        return -1;

    *out = (int) value;

    return 0;
}

const struct devd_module* devd_index_module(const struct devd_index* index,
                                            const char*              name) {
    if (index == NULL || name == NULL)
        return NULL;

    for (int position = 0; position < index->module_count; ++position) {
        if (strcmp(index->modules[position].name, name) == 0)
            return &index->modules[position];
    }

    return NULL;
}

static int parse_module(struct devd_index* index, const char** cursor, int line,
                        char* error, size_t error_size) {
    if (index->module_count == DEVD_MODULE_MAX)
        return fail(error, error_size, line, "too many module records");

    struct devd_module record;
    struct token       token;

    memset(&record, 0, sizeof record);

    int has_name     = 0;
    int has_load     = 0;
    int has_autoload = 0;
    int has_priority = 0;

    while (next_token(cursor, &token)) {
        const char* value        = NULL;
        size_t      value_length = 0;
        const int   key_length   = token_key(&token, &value, &value_length);

        if (key_length < 0)
            return fail(error, error_size, line, "expected key=value");

        if (key_is(&token, key_length, "name")) {
            if (copy_text(record.name, sizeof record.name, value, value_length) < 0)
                return fail(error, error_size, line, "invalid module name");

            has_name = 1;
        }
        else if (key_is(&token, key_length, "load")) {
            if (copy_text(record.load, sizeof record.load, value, value_length) < 0)
                return fail(error, error_size, line, "invalid load file");

            has_load = 1;
        }
        else if (key_is(&token, key_length, "autoload")) {
            unsigned long flag = 0;

            if (parse_unsigned(value, value_length, 1, &flag) < 0)
                return fail(error, error_size, line, "invalid autoload flag");

            record.autoload = (int) flag;
            has_autoload    = 1;
        }
        else if (key_is(&token, key_length, "priority")) {
            if (parse_priority(value, value_length, &record.priority) < 0)
                return fail(error, error_size, line, "invalid priority");

            has_priority = 1;
        }
        else if (key_is(&token, key_length, "depends")) {
            while (value_length != 0) {
                const char*  comma = memchr(value, ',', value_length);
                const size_t part =
                    comma != NULL ? (size_t) (comma - value) : value_length;

                if (record.depends_count == DEVD_DEPENDS_MAX)
                    return fail(error, error_size, line, "too many dependencies");

                if (copy_text(record.depends[record.depends_count], DEVD_NAME_MAX, value,
                              part) < 0)
                    return fail(error, error_size, line, "invalid dependency");

                ++record.depends_count;

                if (comma == NULL)
                    break;

                value_length -= part + 1;
                value += part + 1;
            }
        }
        else
            return fail(error, error_size, line, "unknown module key");
    }

    if (!has_name || !has_load || !has_autoload || !has_priority)
        return fail(error, error_size, line,
                    "module record needs name, load, autoload and priority");

    if (devd_index_module(index, record.name) != NULL)
        return fail(error, error_size, line, "duplicate module record");

    index->modules[index->module_count++] = record;

    return 0;
}

static int parse_match(struct devd_index* index, const char** cursor, int line,
                       char* error, size_t error_size) {
    if (index->match_count == DEVD_MATCH_MAX)
        return fail(error, error_size, line, "too many match records");

    struct devd_match record;
    struct token      token;

    memset(&record, 0, sizeof record);

    int has_module = 0;
    int has_bus    = 0;
    int structured = 0;

    while (next_token(cursor, &token)) {
        const char* value        = NULL;
        size_t      value_length = 0;
        const int   key_length   = token_key(&token, &value, &value_length);

        if (key_length < 0)
            return fail(error, error_size, line, "expected key=value");

        if (key_is(&token, key_length, "name")) {
            if (copy_text(record.module, sizeof record.module, value, value_length) < 0)
                return fail(error, error_size, line, "invalid module name");

            has_module = 1;
        }
        else if (key_is(&token, key_length, "bus")) {
            if (copy_text(record.bus, sizeof record.bus, value, value_length) < 0)
                return fail(error, error_size, line, "invalid bus");

            has_bus = 1;
        }
        else if (key_is(&token, key_length, "modalias")) {
            if (copy_text(record.modalias, sizeof record.modalias, value, value_length) <
                0)
                return fail(error, error_size, line, "invalid modalias");
        }
        else {
            unsigned long number = 0;

            if (key_is(&token, key_length, "vendor")) {
                if (parse_unsigned(value, value_length, 0xffff, &number) < 0)
                    return fail(error, error_size, line, "invalid vendor");

                record.vendor     = (unsigned) number;
                record.has_vendor = 1;
            }
            else if (key_is(&token, key_length, "device")) {
                if (parse_unsigned(value, value_length, 0xffff, &number) < 0)
                    return fail(error, error_size, line, "invalid device");

                record.device     = (unsigned) number;
                record.has_device = 1;
            }
            else if (key_is(&token, key_length, "class")) {
                if (parse_unsigned(value, value_length, 0xff, &number) < 0)
                    return fail(error, error_size, line, "invalid class");

                record.class_code = (unsigned) number;
                record.has_class  = 1;
            }
            else if (key_is(&token, key_length, "subclass")) {
                if (parse_unsigned(value, value_length, 0xff, &number) < 0)
                    return fail(error, error_size, line, "invalid subclass");

                record.subclass     = (unsigned) number;
                record.has_subclass = 1;
            }
            else if (key_is(&token, key_length, "prog-if")) {
                if (parse_unsigned(value, value_length, 0xff, &number) < 0)
                    return fail(error, error_size, line, "invalid prog-if");

                record.prog_if     = (unsigned) number;
                record.has_prog_if = 1;
            }
            else
                return fail(error, error_size, line, "unknown match key");
        }
    }

    structured = has_bus || record.has_vendor || record.has_device || record.has_class ||
                 record.has_subclass || record.has_prog_if;

    if (!has_module)
        return fail(error, error_size, line, "match record needs a module name");

    if (record.modalias[0] != '\0' && structured)
        return fail(error, error_size, line,
                    "modalias cannot be combined with structured fields");

    if (record.modalias[0] == '\0' && !has_bus)
        return fail(error, error_size, line, "match record needs bus or modalias");

    index->matches[index->match_count++] = record;

    return 0;
}

int devd_index_parse(struct devd_index* index, const char* text, char* error,
                     size_t error_size) {
    if (index == NULL || text == NULL)
        return fail(error, error_size, 0, "invalid arguments");

    memset(index, 0, sizeof *index);

    const char* cursor      = text;
    int         line_number = 0;

    while (*cursor != '\0') {
        ++line_number;

        const char* newline = strchr(cursor, '\n');
        size_t length = newline != NULL ? (size_t) (newline - cursor) : strlen(cursor);

        if (length >= DEVD_LINE_MAX)
            return fail(error, error_size, line_number, "line too long");

        char line[DEVD_LINE_MAX];

        memcpy(line, cursor, length);
        line[length] = '\0';

        cursor = newline != NULL ? newline + 1 : cursor + length;

        while (length != 0 && (line[length - 1] == '\r' || line[length - 1] == ' '))
            line[--length] = '\0';

        if (length == 0 || line[0] == '#')
            continue;

        const char*  at = line;
        struct token first;

        if (!next_token(&at, &first))
            continue;

        const int result =
            token_is(&first, "module")
                ? parse_module(index, &at, line_number, error, error_size)
            : token_is(&first, "match")
                ? parse_match(index, &at, line_number, error, error_size)
                : fail(error, error_size, line_number, "unknown record type");

        if (result < 0)
            return -1;
    }

    for (int position = 0; position < index->match_count; ++position) {
        if (devd_index_module(index, index->matches[position].module) == NULL)
            return fail(error, error_size, 0, "match record names an unknown module");
    }

    return 0;
}

int devd_index_load(struct devd_index* index, const char* path, char* error,
                    size_t error_size) {
    if (path == NULL)
        return fail(error, error_size, 0, "invalid arguments");

    FILE* stream = fopen(path, "rb");
    if (stream == NULL)
        return fail(error, error_size, 0, "cannot open the index");

    static char text[DEVD_INDEX_MAX];

    const size_t read   = fread(text, 1, sizeof text - 1, stream);
    const int    failed = ferror(stream);

    (void) fclose(stream);

    if (failed)
        return fail(error, error_size, 0, "cannot read the index");

    text[read] = '\0';

    return devd_index_parse(index, text, error, error_size);
}
