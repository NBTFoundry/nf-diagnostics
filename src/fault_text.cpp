// SPDX-License-Identifier: MPL-2.0
#include "fault_text.hpp"
#include <new>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>
#include <zstd.h>
#ifdef NF_DIAGNOSTICS_TESTING
#include <unistd.h>
#endif
#include "nbt/app/clock.hpp"
#include "nbt/app/completion.hpp"
#include "nbt/app/log.hpp"

namespace diagnostics {
namespace {
struct Catalogue { sqlite3* db; sqlite3_stmt* query; };
// The UI thread's, as everything of SQLite's once a reading was joined.
Catalogue english = {}, selected = {};
const char* language = "en";

// A reading: the thread's own until `finished`, the UI thread's once joined.
// SQLite is built without locks: the two never use it at the same time.
struct Reading {
  Reading() : language("en") {
    english.db = selected.db = NULL;
    english.query = selected.query = NULL;
    assets[0] = wanted[0] = 0;
  }
  char assets[1024];
  char wanted[16];
  Catalogue english, selected;
  const char* language;
  nbt::app::Completion stop;      // asked to end at its next step
  nbt::app::Completion finished;  // nothing of it is touched by its thread any more
};
Reading* reading = NULL;  // going, or ended and not joined yet
pthread_t reader;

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

bool stopping(Reading* work) {
  return work->stop.wait(0) == nbt::app::Completion::kCompleted;
}

void* read_catalogues(void* arg) {
  Reading* work = static_cast<Reading*>(arg);
#ifdef NF_DIAGNOSTICS_TESTING
  // The tests' slow head unit (desktop builds only): the reading starts once
  // the file this names is gone; asked to end, it ends at once.
  const char* hold = getenv("NBT_TEST_FAULT_TITLES_HOLD");
  while (hold && *hold && !access(hold, F_OK) &&
         work->stop.wait(20) != nbt::app::Completion::kCompleted) {
  }
#endif
  const uint64_t started = nbt::app::monotonic_ms();
  // Not zh-TW: the data set's own titles for Taiwan are English.
  static const char* const codes[] = {"en", "de", "fr", "it", "es", "zh", "ja",
                                      "cs", "pl", "pt", "ru", "ko"};
  const char* wanted = "en";
  for (unsigned i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i) {
    if (!strcmp(work->wanted, codes[i])) wanted = codes[i];
  }
  const bool fallback = !stopping(work) && open(work->english, work->assets, "en");
  if (strcmp(wanted, "en") &&
      (stopping(work) ||
       !open(work->selected, work->assets, !strcmp(wanted, "zh") ? "zh-cn" : wanted))) {
    wanted = "en";
  }
  work->language = wanted;
  if (stopping(work)) {
    nbt::app::log_info("fault titles: not read, closing");
  } else {
    nbt::app::log_info("fault titles: %s, English %s, read in %u ms", wanted,
                       fallback ? "available" : "missing",
                       static_cast<unsigned>(nbt::app::monotonic_ms() - started));
  }
  work->finished.complete();
  return NULL;
}

// The reading ended (or is waited for here): its catalogues become ours.
void take() {
  pthread_join(reader, NULL);
  english = reading->english;
  selected = reading->selected;
  language = reading->language;
  delete reading;
  reading = NULL;
}
}  // namespace

bool fault_text_start(const char* assets, const char* wanted) {
  fault_text_close();
  Reading* work = new (std::nothrow) Reading;
  const bool fits = work && work->stop.valid() && work->finished.valid() &&
                    snprintf(work->assets, sizeof(work->assets), "%s", assets ? assets : "") <
                        static_cast<int>(sizeof(work->assets));
  if (fits) snprintf(work->wanted, sizeof(work->wanted), "%s", wanted ? wanted : "");
  if (!fits || pthread_create(&reader, NULL, &read_catalogues, work)) {
    delete work;
    nbt::app::log_info("fault titles: not read, the reading could not start");
    return false;
  }
  reading = work;
  return true;
}
bool fault_text_open(const char* assets, const char* wanted) {
  return fault_text_start(assets, wanted) && fault_text_wait() && (selected.db || english.db);
}
bool fault_text_loading() {
  if (!reading) return false;
  if (reading->finished.wait(0) != nbt::app::Completion::kCompleted) return true;
  take();
  return false;
}
bool fault_text_wait(unsigned wait_ms) {
  if (!reading) return true;
  if (wait_ms && reading->finished.wait(wait_ms) != nbt::app::Completion::kCompleted) return false;
  take();
  return true;
}
void fault_text_cancel() {
  if (reading) reading->stop.complete();
}
bool fault_text_close(unsigned wait_ms) {
  fault_text_cancel();
  if (!fault_text_wait(wait_ms)) return false;
  close(selected);
  close(english);
  language = "en";
  return true;
}
const char* fault_title(uint8_t address, uint32_t dtc) {
  if (fault_text_loading()) return NULL;
  const char* title = lookup(selected, address, dtc);
  return title ? title : lookup(english, address, dtc);
}
const char* fault_language() { return fault_text_loading() ? "en" : language; }
}  // namespace diagnostics
