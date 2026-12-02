/* SPDX-License-Identifier: MPL-2.0 */
/* Only deserialized memory databases: no host/QNX filesystem ABI or locks. */
#include <sqlite3.h>
#include <string.h>
static int no_open(sqlite3_vfs* v, const char* n, sqlite3_file* f, int flags, int* out) {
  (void)v; (void)n; (void)f; (void)flags; (void)out;
  return SQLITE_CANTOPEN;
}
static int no_delete(sqlite3_vfs* v, const char* n, int sync) {
  (void)v; (void)n; (void)sync; return SQLITE_IOERR_DELETE;
}
static int access_file(sqlite3_vfs* v, const char* n, int flags, int* out) {
  (void)v; (void)n; (void)flags; *out = 0; return SQLITE_OK;
}
static int full_path(sqlite3_vfs* v, const char* n, int size, char* out) {
  (void)v;
  if (strlen(n) >= (size_t)size) return SQLITE_CANTOPEN;
  memcpy(out, n, strlen(n) + 1); return SQLITE_OK;
}
static int randomness(sqlite3_vfs* v, int size, char* out) {
  (void)v; memset(out, 0, size); return size;
}
static int sleep_us(sqlite3_vfs* v, int us) { (void)v; return us; }
static int current_time(sqlite3_vfs* v, double* out) {
  (void)v; *out = 2440587.5; return SQLITE_OK;
}
int sqlite3_os_init(void) {
  static sqlite3_vfs memory = {
    .iVersion = 1, .szOsFile = sizeof(sqlite3_file), .mxPathname = 1024,
    .zName = "diagnostics-memory", .xOpen = no_open, .xDelete = no_delete,
    .xAccess = access_file, .xFullPathname = full_path, .xRandomness = randomness,
    .xSleep = sleep_us, .xCurrentTime = current_time
  };
  return sqlite3_vfs_register(&memory, 1);
}
int sqlite3_os_end(void) { return SQLITE_OK; }
