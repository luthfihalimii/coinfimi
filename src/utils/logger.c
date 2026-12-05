#include "logger.h"
#include <stdarg.h>
#include <stdio.h>
#include <strings.h>
#include <time.h>

static LogLevel s_level = LOG_LEVEL_INFO;

void log_set_level(LogLevel level) {
    s_level = level;
}

LogLevel log_get_level(void) {
    return s_level;
}

int log_level_from_string(const char *text, LogLevel *out) {
    if (!text || !out) {
        return -1;
    }
    if (strcasecmp(text, "DEBUG") == 0) {
        *out = LOG_LEVEL_DEBUG;
    } else if (strcasecmp(text, "INFO") == 0) {
        *out = LOG_LEVEL_INFO;
    } else if (strcasecmp(text, "WARN") == 0 || strcasecmp(text, "WARNING") == 0) {
        *out = LOG_LEVEL_WARN;
    } else if (strcasecmp(text, "ERROR") == 0) {
        *out = LOG_LEVEL_ERROR;
    } else {
        return -1;
    }
    return 0;
}

LogLevel log_parse_level(const char *text, LogLevel fallback) {
    LogLevel level = fallback;
    return (log_level_from_string(text, &level) == 0) ? level : fallback;
}

const char *log_level_name(LogLevel level) {
    switch (level) {
        case LOG_LEVEL_DEBUG: return "DEBUG";
        case LOG_LEVEL_INFO:  return "INFO";
        case LOG_LEVEL_WARN:  return "WARN";
        case LOG_LEVEL_ERROR: return "ERROR";
        default:              return "UNKNOWN";
    }
}

void log_write(LogLevel level, const char *format, ...) {
    if (level < s_level || !format) {
        return;
    }

    char timestamp[20] = "";
    time_t now = time(NULL);
    struct tm local;
    if (localtime_r(&now, &local)) {
        strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", &local);
    }

    flockfile(stderr);
    fprintf(stderr, "[%s] %-5s ", timestamp, log_level_name(level));
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    funlockfile(stderr);
}
