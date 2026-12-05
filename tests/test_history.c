#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "cryptex.h"
#include "history/history.h"
#include "utils/config.h"

static char s_original_dir[1024];
static char s_temp_dir[1024];

static void setup_temp_dir(void) {
    char template[] = "/tmp/cryptex_history_XXXXXX";
    assert(getcwd(s_original_dir, sizeof(s_original_dir)) != NULL);
    assert(mkdtemp(template) != NULL);
    snprintf(s_temp_dir, sizeof(s_temp_dir), "%s", template);
    assert(chdir(s_temp_dir) == 0);
}

static void teardown_temp_dir(void) {
    char path[1200];

    snprintf(path, sizeof(path), "%s/data/history.csv", s_temp_dir);
    (void)unlink(path);
    snprintf(path, sizeof(path), "%s/data", s_temp_dir);
    (void)rmdir(path);

    assert(chdir(s_original_dir) == 0);
    (void)rmdir(s_temp_dir);
}

static void test_initialize_creates_file(void) {
    assert(history_initialize() == 0);

    FILE *file = fopen(CRYPTEX_HISTORY_FILE, "r");
    assert(file != NULL);

    char line[128];
    assert(fgets(line, sizeof(line), file) != NULL);
    assert(strstr(line, "timestamp,from_symbol,to_symbol,amount,exchange_rate,result") != NULL);
    fclose(file);
}

static void test_empty_history(void) {
    size_t count = 99;
    Conversion *items = history_load(&count);
    assert(items == NULL);
    assert(count == 0);
}

static void test_save_and_load(void) {
    Conversion input = {0};
    snprintf(input.from_symbol, sizeof(input.from_symbol), "BTC");
    snprintf(input.to_symbol, sizeof(input.to_symbol), "USD");
    snprintf(input.timestamp, sizeof(input.timestamp), "2026-11-04 10:00:00");
    input.amount = FIXED_SCALE / 2;
    input.exchange_rate = 95000 * FIXED_SCALE;
    input.result = 47500 * FIXED_SCALE;

    assert(history_save(&input) == 0);

    size_t count = 0;
    Conversion *items = history_load(&count);
    assert(items != NULL);
    assert(count == 1);
    assert(strcmp(items[0].from_symbol, "BTC") == 0);
    assert(strcmp(items[0].to_symbol, "USD") == 0);
    assert(strcmp(items[0].timestamp, "2026-11-04 10:00:00") == 0);
    assert(items[0].amount == FIXED_SCALE / 2);
    assert(items[0].exchange_rate == 95000 * FIXED_SCALE);
    assert(items[0].result == 47500 * FIXED_SCALE);
    free(items);

    history_display();
}

static void test_corrupt_rows_are_skipped(void) {
    FILE *file = fopen(CRYPTEX_HISTORY_FILE, "a");
    assert(file != NULL);
    assert(fprintf(file, "bad,row\n") >= 0);
    assert(fprintf(file, "2026-11-04 11:00:00,BTC,USD,not-a-number,1.00000000,1.00000000\n") >= 0);
    assert(fclose(file) == 0);

    size_t count = 0;
    Conversion *items = history_load(&count);
    assert(items != NULL && count == 1);
    free(items);
}

static void test_file_permissions(void) {
    struct stat st;
    assert(stat(CRYPTEX_HISTORY_FILE, &st) == 0);
    assert((st.st_mode & 0777) == 0600);
}

static void test_clear_history(void) {
    assert(history_clear() == 0);

    size_t count = 99;
    Conversion *items = history_load(&count);
    assert(items == NULL);
    assert(count == 0);

    FILE *file = fopen(CRYPTEX_HISTORY_FILE, "r");
    assert(file != NULL);

    char line[128];
    assert(fgets(line, sizeof(line), file) != NULL);
    assert(strstr(line, "timestamp,from_symbol,to_symbol,amount,exchange_rate,result") != NULL);
    fclose(file);

    struct stat st;
    assert(stat(CRYPTEX_HISTORY_FILE, &st) == 0);
    assert((st.st_mode & 0777) == 0600);
}

static void test_missing_file(void) {
    assert(unlink(CRYPTEX_HISTORY_FILE) == 0);

    size_t count = 99;
    Conversion *items = history_load(&count);
    assert(items == NULL);
    assert(count == 0);
}

static void test_sqlite_backend(void) {
    FILE *config_file = fopen(CRYPTEX_CONFIG_FILE, "w");
    assert(config_file != NULL);
    assert(fprintf(config_file, "history_backend=sqlite\nlog_level=ERROR\n") >= 0);
    assert(fclose(config_file) == 0);

    AppConfig config;
    assert(config_load(&config, NULL) == 0);
    assert(config.history_backend == HISTORY_BACKEND_SQLITE);
    assert(config.log_level == LOG_LEVEL_ERROR);
    assert(history_initialize() == 0);

    Conversion input = {0};
    snprintf(input.timestamp, sizeof(input.timestamp), "2026-11-04 12:00:00");
    snprintf(input.from_symbol, sizeof(input.from_symbol), "ETH");
    snprintf(input.to_symbol, sizeof(input.to_symbol), "USD");
    input.amount = 2 * FIXED_SCALE;
    input.exchange_rate = 3200 * FIXED_SCALE;
    input.result = 6400 * FIXED_SCALE;
    assert(history_save(&input) == 0);

    size_t count = 0;
    Conversion *items = history_load(&count);
    assert(items != NULL && count == 1);
    assert(strcmp(items[0].from_symbol, "ETH") == 0);
    assert(items[0].result == 6400 * FIXED_SCALE);
    free(items);

    assert(history_clear() == 0);
    items = history_load(&count);
    assert(items == NULL && count == 0);

    assert(unlink(CRYPTEX_CONFIG_FILE) == 0);
    assert(unlink("data/history.db") == 0);
}

int main(void) {
    printf("[TEST] Running test_history...\n");

    setup_temp_dir();
    test_initialize_creates_file();
    test_empty_history();
    test_save_and_load();
    test_corrupt_rows_are_skipped();
    test_file_permissions();
    test_clear_history();
    test_missing_file();
    test_sqlite_backend();
    teardown_temp_dir();

    printf("[TEST] test_history PASSED.\n");
    return 0;
}
