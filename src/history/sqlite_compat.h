#ifndef CRYPTEX_SQLITE_COMPAT_H
#define CRYPTEX_SQLITE_COMPAT_H

/* Use the system header when present; otherwise declare only the stable ABI
 * functions this project uses so builds also work without sqlite3-dev.
 * shortcut: minimal ABI declarations, replace with <sqlite3.h> once dev headers ship everywhere. */
#if defined(__has_include)
#  if __has_include(<sqlite3.h>)
#    include <sqlite3.h>
#    define CRYPTEX_HAVE_SQLITE_HEADER 1
#  endif
#endif

#ifndef CRYPTEX_HAVE_SQLITE_HEADER
#define SQLITE_OK 0
typedef struct sqlite3 sqlite3;
int sqlite3_open(const char *filename, sqlite3 **ppDb);
int sqlite3_close(sqlite3 *db);
int sqlite3_exec(sqlite3 *db, const char *sql,
                 int (*callback)(void *, int, char **, char **),
                 void *arg, char **errmsg);
const char *sqlite3_errmsg(sqlite3 *db);
void sqlite3_free(void *ptr);
#endif

#endif /* CRYPTEX_SQLITE_COMPAT_H */
