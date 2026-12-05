#ifndef CRYPTEX_CONFIG_H
#define CRYPTEX_CONFIG_H

#include <stdbool.h>
#include "logger.h"

#define CRYPTEX_CONFIG_FILE ".cryptexrc"

typedef enum {
    HISTORY_BACKEND_CSV = 0,
    HISTORY_BACKEND_SQLITE
} HistoryBackend;

typedef struct {
    LogLevel log_level;
    long cache_ttl_seconds;
    int retry_attempts;
    HistoryBackend history_backend;
} AppConfig;

/* Loads key=value lines from path (NULL means .cryptexrc in cwd).
 * Missing file is not an error: built-in defaults are used. */
int config_load(AppConfig *out, const char *path);
const AppConfig *config_get(void);

#endif /* CRYPTEX_CONFIG_H */
