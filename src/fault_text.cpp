// SPDX-License-Identifier: MPL-2.0
#include "fault_text.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>
#include <zstd.h>
#include "nbt/app/log.hpp"

namespace diagnostics {
namespace {
struct Catalogue { sqlite3* db; sqlite3_stmt* query; };
Catalogue english = {}, selected = {};
const char* language = "en";

void close(Catalogue& cat) {
  sqlite3_finalize(cat.query);
  sqlite3_close(cat.db);
  cat.query = NULL;
  cat.db = NULL;
}

bool open(Catalogue& cat, const char* assets, const char* code) {
  if (!assets || !*assets) return false;
  char path[1024];
  const int length = snprintf(path, sizeof(path), "%s/%s.sqlite.zst", assets, code);
  if (length < 0 || static_cast<size_t>(length) >= sizeof(path)) return false;
  FILE* file = fopen(path, "rb");
  if (!file) return false;
  unsigned char* compressed = NULL;
  unsigned char* data = NULL;
  bool ok = false;
  do {
    if (fseek(file, 0, SEEK_END)) break;
    const long packed = ftell(file);
    if (packed <= 0 || packed > 8 * 1024 * 1024 || fseek(file, 0, SEEK_SET)) break;
    compressed = static_cast<unsigned char*>(malloc(static_cast<size_t>(packed)));
    if (!compressed || fread(compressed, 1, packed, file) != static_cast<size_t>(packed)) break;
    const unsigned long long bytes = ZSTD_getFrameContentSize(compressed, packed);
    if (bytes < 100 || bytes > 32 * 1024 * 1024) break;
    data = static_cast<unsigned char*>(sqlite3_malloc64(bytes + 32));
    if (!data) break;
    const size_t decoded = ZSTD_decompress(data, bytes, compressed, packed);
    if (ZSTD_isError(decoded) || decoded != bytes || memcmp(data, "SQLite format 3\0", 16)) break;
    memset(data + bytes, 0, 32);
    if (sqlite3_open(":memory:", &cat.db) != SQLITE_OK) break;
    // deserialize frees data on failure too when FREEONCLOSE is set.
    const int result = sqlite3_deserialize(cat.db, "main", data, bytes, bytes,
        SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_READONLY);
    data = NULL;
    if (result != SQLITE_OK) break;
    sqlite3_limit(cat.db, SQLITE_LIMIT_LENGTH, 1024 * 1024);
    ok = sqlite3_prepare_v2(cat.db,
        "SELECT title FROM fault WHERE address=?1 AND code=?2 ORDER BY rowid LIMIT 1",
        -1, &cat.query, NULL) == SQLITE_OK;
  } while (false);
  sqlite3_free(data);
  free(compressed);
  fclose(file);
  if (!ok) close(cat);
  return ok;
}

const char* lookup(Catalogue& cat, uint8_t address, uint32_t dtc) {
  if (!cat.query) return NULL;
  sqlite3_reset(cat.query);
  sqlite3_bind_int(cat.query, 1, address);
  sqlite3_bind_int(cat.query, 2, dtc & 0xFFFFFFu);
  if (sqlite3_step(cat.query) != SQLITE_ROW) return NULL;
  const char* text = reinterpret_cast<const char*>(sqlite3_column_text(cat.query, 0));
  return text && *text ? text : NULL;
}
}  // namespace

bool fault_text_open(const char* assets, const char* wanted) {
  fault_text_close();
  // Not zh-TW: the data set's own titles for Taiwan are English.
  static const char* const codes[] = {"en", "de", "fr", "it", "es", "zh", "ja",
                                      "cs", "pl", "pt", "ru", "ko"};
  for (unsigned i = 0; wanted && i < sizeof(codes) / sizeof(codes[0]); ++i) {
    if (!strcmp(wanted, codes[i])) language = codes[i];
  }
  const bool fallback = open(english, assets, "en");
  if (strcmp(language, "en") &&
      !open(selected, assets, !strcmp(language, "zh") ? "zh-cn" : language)) language = "en";
  nbt::app::log_info("fault titles: %s, English %s", language, fallback ? "available" : "missing");
  return selected.db || english.db;
}
void fault_text_close() {
  close(selected);
  close(english);
  language = "en";
}
const char* fault_title(uint8_t address, uint32_t dtc) {
  const char* title = lookup(selected, address, dtc);
  return title ? title : lookup(english, address, dtc);
}
const char* fault_language() { return language; }
}  // namespace diagnostics
