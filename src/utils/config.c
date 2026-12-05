#include "config.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define CONFIG_LINE_SIZE 256
#define CONFIG_MAX_TTL 86400L

static AppConfig s_config = {
    LOG_LEVEL_INFO,
    300L,
    2,
    HISTORY_BACKEND_CSV
};

static void trim(char *text) {
    char *start = text;
    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') {
        start++;
    }
    if (start != text) {
        memmove(text, start, strlen(start) + 1);
    }
    size_t length = strlen(text);
    while (length > 0) {
        char last = text[length - 1];
        if (last == ' ' || last == '\t' || last == '\r' || last == '\n') {
            text[--length] = '\0';
        } else {
            break;
        }
    }
}

static int parse_long(const char *text, long minimum, long maximum, long *out) {
    char *end = NULL;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value < minimum || value > maximum) {
        return -1;
    }
    *out = value;
    return 0;
}

static void apply_line(AppConfig *config, const char *key, const char *value) {
    long number = 0;

    if (strcasecmp(key, "log_level") == 0) {
        LogLevel level = config->log_level;
        if (log_level_from_string(value, &level) == 0) {
            config->log_level = level;
        } else {
            log_warn("config: invalid log_level '%s'", value);
        }
    } else if (strcasecmp(key, "cache_ttl_seconds") == 0) {
        if (parse_long(value, 0, CONFIG_MAX_TTL, &number) == 0) {
            config->cache_ttl_seconds = number;
        } else {
            log_warn("config: invalid cache_ttl_seconds '%s'", value);
        }
    } else if (strcasecmp(key, "retry_attempts") == 0) {
        if (parse_long(value, 0, 5, &number) == 0) {
            config->retry_attempts = (int)number;
        } else {
            log_warn("config: invalid retry_attempts '%s'", value);
        }
    } else if (strcasecmp(key, "history_backend") == 0) {
        if (strcasecmp(value, "sqlite") == 0) {
            config->history_backend = HISTORY_BACKEND_SQLITE;
        } else if (strcasecmp(value, "csv") == 0) {
            config->history_backend = HISTORY_BACKEND_CSV;
        } else {
            log_warn("config: invalid history_backend '%s'", value);
        }
    } else {
        log_warn("config: unknown key '%s'", key);
    }
}

int config_load(AppConfig *out, const char *path) {
    if (!out) {
        return -1;
    }

    *out = s_config;
    FILE *file = fopen(path ? path : CRYPTEX_CONFIG_FILE, "r");
    if (!file) {
        return 0;
    }

    AppConfig config = s_config;
    char line[CONFIG_LINE_SIZE];
    while (fgets(line, sizeof(line), file)) {
        trim(line);
        if (line[0] == '\0' || line[0] == '#') {
            continue;
        }
        char *equals = strchr(line, '=');
        if (!equals) {
            log_warn("config: ignoring malformed line '%s'", line);
            continue;
        }
        *equals = '\0';
        char *key = line;
        char *value = equals + 1;
        trim(key);
        trim(value);
        if (*key == '\0' || *value == '\0') {
            log_warn("config: ignoring incomplete key=value line");
            continue;
        }
        apply_line(&config, key, value);
    }

    if (ferror(file)) {
        fclose(file);
        return -1;
    }
    fclose(file);

    s_config = config;
    *out = config;
    return 0;
}

const AppConfig *config_get(void) {
    return &s_config;
}
