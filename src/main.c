#include <stdio.h>
#include <stdlib.h>
#include "cryptex.h"
#include "api/api_client.h"
#include "utils/config.h"
#include "utils/logger.h"
#include "history/history.h"
#include "market/market.h"
#include "ui/menu.h"

CryptexStatus app_initialize(void) {
    AppConfig config = {0};
    if (config_load(&config, NULL) != 0) {
        fprintf(stderr, "Warning: Failed to read %s, using defaults\n", CRYPTEX_CONFIG_FILE);
    }
    log_set_level(config.log_level);
    log_debug("config: log=%s ttl=%lds retries=%d backend=%s",
              log_level_name(config.log_level), config.cache_ttl_seconds,
              config.retry_attempts,
              config.history_backend == HISTORY_BACKEND_SQLITE ? "sqlite" : "csv");

    CryptexStatus status = api_client_init();
    if (status != CRYPTEX_OK) {
        fprintf(stderr, "Failed to initialize API client\n");
        return status;
    }

    if (history_initialize() != 0) {
        fprintf(stderr, "Warning: Failed to initialize history storage\n");
    }

    market_init();
    return CRYPTEX_OK;
}

void app_cleanup(void) {
    api_client_cleanup();
}

int main(int argc, char **argv) {
    if (app_initialize() != CRYPTEX_OK) {
        return EXIT_FAILURE;
    }

    int status = EXIT_SUCCESS;
    if (argc > 1) {
        status = run_cli(argc, argv);
    } else {
        main_menu();
    }

    app_cleanup();
    return status;
}
