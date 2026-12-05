#ifndef CRYPTEX_LOGGER_H
#define CRYPTEX_LOGGER_H

typedef enum {
    LOG_LEVEL_DEBUG = 0,
    LOG_LEVEL_INFO,
    LOG_LEVEL_WARN,
    LOG_LEVEL_ERROR
} LogLevel;

void log_set_level(LogLevel level);
LogLevel log_get_level(void);
LogLevel log_parse_level(const char *text, LogLevel fallback);
int log_level_from_string(const char *text, LogLevel *out);
const char *log_level_name(LogLevel level);
void log_write(LogLevel level, const char *format, ...);

#define log_debug(...) log_write(LOG_LEVEL_DEBUG, __VA_ARGS__)
#define log_info(...) log_write(LOG_LEVEL_INFO, __VA_ARGS__)
#define log_warn(...) log_write(LOG_LEVEL_WARN, __VA_ARGS__)
#define log_error(...) log_write(LOG_LEVEL_ERROR, __VA_ARGS__)

#endif /* CRYPTEX_LOGGER_H */
