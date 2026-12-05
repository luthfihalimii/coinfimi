#include "history.h"
#include "sqlite_compat.h"
#include "utils/config.h"
#include "utils/logger.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define HISTORY_LINE_SIZE 256
#define HISTORY_INITIAL_CAPACITY 16
#define HISTORY_DISPLAY_LIMIT 20
#define HISTORY_SEPARATOR "------------------------------------------------------------------------------"
#define HISTORY_HEADER "timestamp,from_symbol,to_symbol,amount,exchange_rate,result\n"
#define HISTORY_DB_FILE "data/history.db"
#define HISTORY_LOCK_FILE "data/history.lock"

static int s_lock_fd = -1;

static int valid_symbol(const char *symbol) {
    if (!symbol || symbol[0] == '\0' || strlen(symbol) >= MAX_SYMBOL_LEN) {
        return 0;
    }
    for (const char *p = symbol; *p; p++) {
        if (!isalnum((unsigned char)*p)) {
            return 0;
        }
    }
    return 1;
}

static int valid_timestamp(const char *text) {
    if (!text || strlen(text) != 19) {
        return 0;
    }
    for (int i = 0; i < 19; i++) {
        if (i == 4 || i == 7) {
            if (text[i] != '-') return 0;
        } else if (i == 10) {
            if (text[i] != ' ') return 0;
        } else if (i == 13 || i == 16) {
            if (text[i] != ':') return 0;
        } else if (!isdigit((unsigned char)text[i])) {
            return 0;
        }
    }
    return 1;
}

static int valid_conversion(const Conversion *conversion) {
    return conversion && valid_timestamp(conversion->timestamp) &&
           valid_symbol(conversion->from_symbol) && valid_symbol(conversion->to_symbol) &&
           conversion->amount > 0 && conversion->amount != FIXED_INVALID &&
           conversion->exchange_rate > 0 && conversion->exchange_rate != FIXED_INVALID &&
           conversion->result > 0 && conversion->result != FIXED_INVALID;
}

static int lock_history(int operation) {
    if (s_lock_fd < 0) {
        s_lock_fd = open(HISTORY_LOCK_FILE, O_CREAT | O_RDWR, 0600);
        if (s_lock_fd < 0) {
            return -1;
        }
    }
    while (flock(s_lock_fd, operation) == -1) {
        if (errno != EINTR) {
            return -1;
        }
    }
    return 0;
}

static void unlock_history(void) {
    if (s_lock_fd >= 0) {
        (void)flock(s_lock_fd, LOCK_UN);
    }
}

static int write_header(FILE *file) {
    return fputs(HISTORY_HEADER, file) >= 0 ? 0 : -1;
}

static int replace_csv_header_only(void) {
    const char *temporary = "data/history.csv.tmp";
    FILE *file = fopen(temporary, "wx");
    if (!file) {
        return -1;
    }
    if (fchmod(fileno(file), 0600) != 0) {
        fclose(file);
        (void)unlink(temporary);
        return -1;
    }
    int status = write_header(file);
    if (status == 0) {
        status = fflush(file);
    }
    if (status == 0) {
        status = fsync(fileno(file));
    }
    if (fclose(file) != 0) {
        status = -1;
    }
    if (status == 0) {
        status = rename(temporary, CRYPTEX_HISTORY_FILE);
    }
    if (status != 0) {
        (void)unlink(temporary);
    }
    return status;
}

/* Caller must hold the shared or exclusive history lock. */
static Conversion *csv_load_unlocked(size_t *out_count) {
    *out_count = 0;
    FILE *file = fopen(CRYPTEX_HISTORY_FILE, "r");
    if (!file) {
        return NULL;
    }

    char line[HISTORY_LINE_SIZE];
    if (!fgets(line, sizeof(line), file)) {
        fclose(file);
        return NULL;
    }
    char header[HISTORY_LINE_SIZE];
    snprintf(header, sizeof(header), "%s", HISTORY_HEADER);
    size_t header_length = strlen(header);
    if (header_length == 0 || header[header_length - 1] == '\n') {
        header[--header_length] = '\0';
    }
    line[strcspn(line, "\r\n")] = '\0';
    if (strncmp(line, header, header_length) != 0 || line[header_length] != '\0') {
        fclose(file);
        return NULL;
    }

    Conversion *items = NULL;
    size_t count = 0;
    size_t capacity = 0;

    while (fgets(line, sizeof(line), file)) {
        if (strchr(line, '\n') == NULL && !feof(file)) {
            int discarded = 0;
            int ch;
            while ((ch = fgetc(file)) != '\n' && ch != EOF) {
                discarded++;
            }
            log_warn("history: skipped an overlong line");
            (void)discarded;
            continue;
        }

        char timestamp[32] = "";
        char from[16] = "";
        char to[16] = "";
        char amount[64] = "";
        char rate[64] = "";
        char result[64] = "";
        int fields = sscanf(line, "%31[^,],%15[^,],%15[^,],%63[^,],%63[^,],%63[^,]",
                            timestamp, from, to, amount, rate, result);
        timestamp[strcspn(timestamp, "\r\n")] = '\0';
        result[strcspn(result, "\r\n")] = '\0';

        Conversion conversion;
        memset(&conversion, 0, sizeof(conversion));
        if (fields == 6) {
            snprintf(conversion.timestamp, sizeof(conversion.timestamp), "%s", timestamp);
            snprintf(conversion.from_symbol, sizeof(conversion.from_symbol), "%s", from);
            snprintf(conversion.to_symbol, sizeof(conversion.to_symbol), "%s", to);
        }
        if (fields != 6 || fixed_parse(amount, &conversion.amount) != 0 ||
            fixed_parse(rate, &conversion.exchange_rate) != 0 ||
            fixed_parse(result, &conversion.result) != 0 ||
            !valid_conversion(&conversion)) {
            log_warn("history: skipped malformed row");
            continue;
        }

        if (count == capacity) {
            size_t new_capacity = (capacity == 0) ? HISTORY_INITIAL_CAPACITY : capacity * 2;
            Conversion *new_items = realloc(items, new_capacity * sizeof(*items));
            if (!new_items) {
                free(items);
                fclose(file);
                return NULL;
            }
            items = new_items;
            capacity = new_capacity;
        }
        items[count++] = conversion;
    }

    fclose(file);
    *out_count = count;
    return items;
}

static Conversion *csv_load(size_t *out_count) {
    if (lock_history(LOCK_SH) != 0) {
        *out_count = 0;
        return NULL;
    }
    Conversion *items = csv_load_unlocked(out_count);
    unlock_history();
    return items;
}

static int csv_save(const Conversion *conversion) {
    char line[HISTORY_LINE_SIZE];
    char amount[32];
    char rate[32];
    char result[32];
    fixed_to_string(conversion->amount, amount, sizeof(amount));
    fixed_to_string(conversion->exchange_rate, rate, sizeof(rate));
    fixed_to_string(conversion->result, result, sizeof(result));

    int written = snprintf(line, sizeof(line), "%s,%s,%s,%s,%s,%s\n",
                           conversion->timestamp, conversion->from_symbol,
                           conversion->to_symbol, amount, rate, result);
    if (written < 0 || (size_t)written >= sizeof(line)) {
        return -1;
    }

    if (lock_history(LOCK_EX) != 0) {
        return -1;
    }
    FILE *file = fopen(CRYPTEX_HISTORY_FILE, "a");
    if (!file) {
        unlock_history();
        return -1;
    }
    (void)fchmod(fileno(file), 0600);
    int status = fputs(line, file) >= 0 ? 0 : -1;
    if (status == 0) {
        status = fflush(file);
    }
    if (status == 0) {
        status = fsync(fileno(file));
    }
    if (fclose(file) != 0) {
        status = -1;
    }
    unlock_history();
    return status;
}

static int csv_clear(void) {
    if (lock_history(LOCK_EX) != 0) {
        return -1;
    }
    int status = replace_csv_header_only();
    unlock_history();
    return status;
}

static sqlite3 *db_open(void) {
    sqlite3 *db = NULL;
    if (sqlite3_open(HISTORY_DB_FILE, &db) != SQLITE_OK || !db) {
        if (db) {
            log_error("history database error: %s", sqlite3_errmsg(db));
            sqlite3_close(db);
        }
        return NULL;
    }
    if (sqlite3_exec(db,
                     "CREATE TABLE IF NOT EXISTS conversions ("
                     "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                     "timestamp TEXT NOT NULL, from_symbol TEXT NOT NULL,"
                     "to_symbol TEXT NOT NULL, amount TEXT NOT NULL,"
                     "exchange_rate TEXT NOT NULL, result TEXT NOT NULL);",
                     NULL, NULL, NULL) != SQLITE_OK) {
        log_error("history database error: %s", sqlite3_errmsg(db));
        sqlite3_close(db);
        return NULL;
    }
    return db;
}

static size_t sql_escape(const char *text, char *out, size_t size) {
    size_t pos = 0;
    for (const char *p = text; *p && pos + 2 < size; p++) {
        if (*p == '\'') {
            out[pos++] = '\'';
        }
        out[pos++] = *p;
    }
    out[pos] = '\0';
    return pos;
}

/* Caller must hold the exclusive history lock. shortcut: values are escaped
 * manually; upgrade to sqlite3_bind_text if arbitrary strings are ever stored. */
static int sqlite_insert_unlocked(const Conversion *conversion) {
    char timestamp[64];
    char from[64];
    char to[64];
    char amount[32];
    char rate[32];
    char result[32];
    sql_escape(conversion->timestamp, timestamp, sizeof(timestamp));
    sql_escape(conversion->from_symbol, from, sizeof(from));
    sql_escape(conversion->to_symbol, to, sizeof(to));
    fixed_to_string(conversion->amount, amount, sizeof(amount));
    fixed_to_string(conversion->exchange_rate, rate, sizeof(rate));
    fixed_to_string(conversion->result, result, sizeof(result));

    char sql[512];
    snprintf(sql, sizeof(sql),
             "INSERT INTO conversions (timestamp,from_symbol,to_symbol,amount,exchange_rate,result) "
             "VALUES ('%s','%s','%s','%s','%s','%s');",
             timestamp, from, to, amount, rate, result);

    sqlite3 *db = db_open();
    int status = -1;
    if (db) {
        status = (sqlite3_exec(db, sql, NULL, NULL, NULL) == SQLITE_OK) ? 0 : -1;
        if (status != 0) {
            log_error("history database insert failed: %s", sqlite3_errmsg(db));
        }
        sqlite3_close(db);
    }
    return status;
}

static int sqlite_save(const Conversion *conversion) {
    if (lock_history(LOCK_EX) != 0) {
        return -1;
    }
    int status = sqlite_insert_unlocked(conversion);
    unlock_history();
    return status;
}

typedef struct {
    Conversion *items;
    size_t count;
    size_t capacity;
    int failed;
} LoadContext;

static int load_callback(void *argument, int columns, char **values, char **names) {
    LoadContext *context = argument;
    (void)names;
    if (columns != 6) {
        return 0;
    }

    Conversion conversion;
    memset(&conversion, 0, sizeof(conversion));
    snprintf(conversion.timestamp, sizeof(conversion.timestamp), "%s", values[0] ? values[0] : "");
    snprintf(conversion.from_symbol, sizeof(conversion.from_symbol), "%s", values[1] ? values[1] : "");
    snprintf(conversion.to_symbol, sizeof(conversion.to_symbol), "%s", values[2] ? values[2] : "");
    if (fixed_parse(values[3] ? values[3] : "", &conversion.amount) != 0 ||
        fixed_parse(values[4] ? values[4] : "", &conversion.exchange_rate) != 0 ||
        fixed_parse(values[5] ? values[5] : "", &conversion.result) != 0 ||
        !valid_conversion(&conversion)) {
        log_warn("history: skipped malformed database row");
        return 0;
    }

    if (context->count == context->capacity) {
        size_t new_capacity = (context->capacity == 0) ? HISTORY_INITIAL_CAPACITY : context->capacity * 2;
        Conversion *items = realloc(context->items, new_capacity * sizeof(*items));
        if (!items) {
            context->failed = 1;
            return 1;
        }
        context->items = items;
        context->capacity = new_capacity;
    }
    context->items[context->count++] = conversion;
    return 0;
}

static Conversion *sqlite_load(size_t *out_count) {
    *out_count = 0;
    if (lock_history(LOCK_SH) != 0) {
        return NULL;
    }
    sqlite3 *db = db_open();
    LoadContext context = {0};
    if (db) {
        int rc = sqlite3_exec(db,
                              "SELECT timestamp,from_symbol,to_symbol,amount,exchange_rate,result "
                              "FROM conversions ORDER BY id;",
                              load_callback, &context, NULL);
        if (rc != SQLITE_OK) {
            log_error("history database query failed: %s", sqlite3_errmsg(db));
        }
        sqlite3_close(db);
    }
    unlock_history();

    if (context.failed || context.count == 0) {
        free(context.items);
        return NULL;
    }
    *out_count = context.count;
    return context.items;
}

static int sqlite_clear(void) {
    if (lock_history(LOCK_EX) != 0) {
        return -1;
    }
    sqlite3 *db = db_open();
    int status = -1;
    if (db) {
        status = (sqlite3_exec(db, "DELETE FROM conversions;", NULL, NULL, NULL) == SQLITE_OK) ? 0 : -1;
        sqlite3_close(db);
    }
    unlock_history();
    return status;
}

static int uses_sqlite(void) {
    return config_get()->history_backend == HISTORY_BACKEND_SQLITE;
}

int history_initialize(void) {
    struct stat st;
    if (stat("data", &st) == -1) {
        if (mkdir("data", 0700) != 0) {
            log_error("cannot create data directory: %s", strerror(errno));
            return -1;
        }
    }

    if (lock_history(LOCK_EX) != 0) {
        return -1;
    }
    (void)fchmod(s_lock_fd, 0600);

    int status = 0;
    if (uses_sqlite()) {
        struct stat db_st;
        int db_missing = (stat(HISTORY_DB_FILE, &db_st) == -1);
        sqlite3 *db = db_open();
        if (!db) {
            unlock_history();
            return -1;
        }
        sqlite3_close(db);
        (void)chmod(HISTORY_DB_FILE, 0600);

        if (db_missing) {
            size_t count = 0;
            Conversion *rows = csv_load_unlocked(&count);
            if (rows) {
                for (size_t i = 0; i < count; i++) {
                    if (sqlite_insert_unlocked(&rows[i]) != 0) {
                        log_warn("history: failed to migrate row %zu", i);
                    }
                }
                log_info("migrated %zu history rows from CSV to SQLite", count);
            }
            free(rows);
        }
    } else {
        FILE *file = fopen(CRYPTEX_HISTORY_FILE, "r");
        if (!file) {
            status = replace_csv_header_only();
        } else {
            char line[HISTORY_LINE_SIZE];
            int valid = (fgets(line, sizeof(line), file) != NULL);
            fclose(file);
            if (valid) {
                char header[HISTORY_LINE_SIZE];
                snprintf(header, sizeof(header), "%s", HISTORY_HEADER);
                size_t header_length = strlen(header);
                if (header_length && header[header_length - 1] == '\n') {
                    header[--header_length] = '\0';
                }
                line[strcspn(line, "\r\n")] = '\0';
                valid = (strncmp(line, header, header_length) == 0 && line[header_length] == '\0');
            }
            if (!valid) {
                char quarantine[128];
                snprintf(quarantine, sizeof(quarantine), "%s.corrupt.%ld",
                         CRYPTEX_HISTORY_FILE, (long)time(NULL));
                if (rename(CRYPTEX_HISTORY_FILE, quarantine) != 0) {
                    log_error("cannot quarantine corrupt history: %s", strerror(errno));
                    status = -1;
                } else {
                    log_warn("history: corrupt file quarantined at %s", quarantine);
                    status = replace_csv_header_only();
                }
            }
            if (status == 0) {
                (void)chmod(CRYPTEX_HISTORY_FILE, 0600);
            }
        }
        if (status != 0) {
            log_error("cannot initialize history file: %s", strerror(errno));
        }
    }

    unlock_history();
    return status;
}

int history_save(const Conversion *conversion) {
    if (!valid_conversion(conversion)) {
        log_warn("history: refusing to store an invalid conversion");
        return -1;
    }
    return uses_sqlite() ? sqlite_save(conversion) : csv_save(conversion);
}

Conversion *history_load(size_t *out_count) {
    if (out_count) {
        *out_count = 0;
    }
    if (!out_count) {
        return NULL;
    }
    return uses_sqlite() ? sqlite_load(out_count) : csv_load(out_count);
}

int history_clear(void) {
    return uses_sqlite() ? sqlite_clear() : csv_clear();
}

void history_display(void) {
    size_t count = 0;
    Conversion *items = history_load(&count);

    printf("%s\n", HISTORY_SEPARATOR);
    if (!items || count == 0) {
        printf(" No conversion history yet.\n");
        printf("%s\n", HISTORY_SEPARATOR);
        free(items);
        return;
    }

    size_t start = (count > HISTORY_DISPLAY_LIMIT) ? count - HISTORY_DISPLAY_LIMIT : 0;
    if (start > 0) {
        printf(" Showing last %d of %zu conversions.\n", HISTORY_DISPLAY_LIMIT, count);
        printf("%s\n", HISTORY_SEPARATOR);
    }

    printf(" %-19s %-12s %14s %14s %14s\n",
           "TIMESTAMP", "PAIR", "AMOUNT", "RATE", "RESULT");
    printf("%s\n", HISTORY_SEPARATOR);

    for (size_t i = start; i < count; i++) {
        char pair[40];
        char amount[48];
        char rate[48];
        char result[48];
        snprintf(pair, sizeof(pair), "%s -> %s", items[i].from_symbol, items[i].to_symbol);
        fixed_to_precision(items[i].amount, 8, amount, sizeof(amount));
        fixed_to_precision(items[i].exchange_rate, 8, rate, sizeof(rate));
        fixed_to_precision(items[i].result, 8, result, sizeof(result));
        printf(" %-19s %-12s %14s %14s %14s\n",
               items[i].timestamp, pair, amount, rate, result);
    }

    printf("%s\n", HISTORY_SEPARATOR);
    printf(" Total conversions: %zu\n", count);
    free(items);
}
