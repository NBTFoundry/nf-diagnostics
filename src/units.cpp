// SPDX-License-Identifier: MPL-2.0
#include "units.hpp"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace diagnostics {

/* Their usual addresses on F-series cars, behind the gateway; a car without
 * one gives no answer there. */
const Unit kUnits[kUnitCount] = {
    {0x12, "DME", "engine", true},     {0x13, "DME2", "second engine", true},
    {0x18, "EGS", "gearbox", true},    {0x19, "VTG", "transfer case", false},
    {0x29, "DSC", "stability", false}, {0x01, "ACSM", "airbags", false},
    {0x30, "EPS", "steering", false},  {0x40, "BDC", "body", false},
};

namespace {

// UDS status bits (ISO 14229-1); a read keeps test failed, pending, confirmed
// (kFaultMask).
const uint8_t kTestFailed = 0x01, kFailedThisCycle = 0x02, kPending = 0x04, kConfirmed = 0x08,
              kNotTestedSinceClear = 0x10, kFailedSinceClear = 0x20, kNotTestedThisCycle = 0x40,
              kWarningLight = 0x80;

void append(char* out, size_t size, const char* text) {
  const size_t used = strlen(out);
  if (used + 1 < size) snprintf(out + used, size - used, "%s", text);
}

/* snprintf, ending with "..." when the text does not fit. */
void put(char* out, size_t size, const char* format, ...) {
  va_list args;
  va_start(args, format);
  const int n = vsnprintf(out, size, format, args);
  va_end(args);
  if (n >= 0 && static_cast<size_t>(n) >= size && size > 4) memcpy(out + size - 4, "...", 4);
}

/* Codes a unit has: its own, or when it lists none, its OBD codes (the same
 * faults are usually in both). */
unsigned unit_codes(const UnitResult& result) {
  return static_cast<unsigned>(result.total ? result.total : result.obd_count);
}

void obd_state(uint8_t kinds, char* out, size_t size) {
  char text[32];
  obd_kinds(kinds, text, sizeof(text));
  snprintf(out, size, "OBD %s", text);
}

void add_line(CodePage* page, const char* text) {
  if (page->lines < kPageLines) put(page->line[page->lines++], kLineMax, "%s", text);
}

}  // namespace

size_t parse_codes(const uint8_t* data, size_t size, Code* out, size_t max, size_t* total) {
  size_t kept = 0, all = 0;
  // 4 bytes per code (Diag::codes leaves out 59 02 and the availability mask).
  for (size_t at = 0; data && at + 4 <= size; at += 4) {
    const uint8_t status = data[at + 3];
    if (!(status & (kTestFailed | kPending | kConfirmed))) continue;
    ++all;
    if (out && kept < max) {
      out[kept].dtc = static_cast<uint32_t>(data[at]) << 16 |
                      static_cast<uint32_t>(data[at + 1]) << 8 | data[at + 2];
      out[kept].status = status;
      ++kept;
    }
  }
  if (total) *total = all;
  return kept;
}

void format_code(uint32_t dtc, char out[7]) {
  snprintf(out, 7, "%06X", static_cast<unsigned>(dtc & 0xFFFFFFu));
}

const char* code_state(uint8_t status) {
  return status & kTestFailed ? "active" : status & kConfirmed ? "stored" : "pending";
}

void code_note(uint8_t status, char* out, size_t size) {
  const bool earlier = (status & kFailedThisCycle) && !(status & kTestFailed);
  snprintf(out, size, "%s%s%s", status & kWarningLight ? "warning light on" : "",
           status & kWarningLight && earlier ? ", " : "", earlier ? "failed this drive" : "");
}

void summary(const UnitResult& result, char* out, size_t size) {
  switch (result.state) {
    case UnitResult::kNotRead:
      snprintf(out, size, "not read");
      return;
    case UnitResult::kReading:
      snprintf(out, size, "reading...");
      return;
    case UnitResult::kClearing:
      snprintf(out, size, "clearing...");
      return;
    case UnitResult::kNoAnswer:
      snprintf(out, size, "no answer");
      return;
    case UnitResult::kRefused:
      snprintf(out, size, "refused (%02X)", result.nrc);
      return;
    case UnitResult::kNoRoute:
      snprintf(out, size, result.most ? "not reached" : "no gateway");
      return;
    case UnitResult::kBusy:
      snprintf(out, size, "gateway busy");
      return;
    case UnitResult::kNotParked:
      snprintf(out, size, "stop the car to clear");
      return;
    case UnitResult::kFailed:
      snprintf(out, size, "failed");
      return;
    case UnitResult::kRead:
      break;
  }
  if (!result.total && result.obd_count) {
    snprintf(out, size, "%u OBD code%s", static_cast<unsigned>(result.obd_count),
             result.obd_count == 1 ? "" : "s");
  } else if (!result.total) {
    snprintf(out, size, result.cleared ? "cleared, no codes" : "no codes");
  } else {
    snprintf(out, size, "%u code%s", static_cast<unsigned>(result.total),
             result.total == 1 ? "" : "s");
  }
}

void overall(const UnitResult* results, bool busy, bool brief, char* out, size_t size) {
  unsigned codes = 0, units = 0, read = 0, failed = 0, unrouted = 0;
  for (unsigned i = 0; i < kUnitCount; ++i) {
    const UnitResult::State state = results[i].state;
    if (state == UnitResult::kRead) {
      ++read;
      codes += unit_codes(results[i]);
      units += unit_codes(results[i]) ? 1u : 0u;
    } else if (state != UnitResult::kNotRead && state != UnitResult::kReading &&
               state != UnitResult::kClearing) {
      ++failed;
      unrouted += state == UnitResult::kNoRoute ? 1u : 0u;
    }
  }
  if (busy) {
    snprintf(out, size, brief ? "Reading..." : "Reading the car...");
  } else if (codes) {
    if (brief) {
      snprintf(out, size, "%u fault code%s", codes, codes == 1 ? "" : "s");
    } else {
      snprintf(out, size, "%u fault code%s in %u unit%s.", codes, codes == 1 ? "" : "s", units,
               units == 1 ? "" : "s");
    }
  } else if (read) {
    snprintf(out, size, brief ? "No fault codes" : "No fault codes.");
  } else if (failed && unrouted == failed) {
    snprintf(out, size, brief ? "No gateway" : "No gateway reached.");
  } else if (failed) {
    snprintf(out, size, brief ? "No answer" : "No unit answered.");
  } else {
    snprintf(out, size, brief ? "Not read" : "Not read yet.");
  }
}

void advice(const UnitResult* results, char* out, size_t size) {
  bool answered = false, most = false, tried = false;
  for (unsigned i = 0; i < kUnitCount; ++i) {
    const UnitResult::State state = results[i].state;
    const bool answer = state == UnitResult::kRead || state == UnitResult::kRefused ||
                        state == UnitResult::kNotParked;
    answered = answered || answer;
    most = most || (answer && results[i].most);
    tried = tried || state == UnitResult::kNoAnswer || state == UnitResult::kNoRoute || answer;
  }
  out[0] = 0;
  // The engine computer (the first unit) sleeps with the ignition off, while
  // the body controller still answers.
  const UnitResult& engine = results[0];
  const bool silent = engine.state == UnitResult::kNoAnswer ||
                      (engine.state == UnitResult::kNoRoute && (engine.most || answered));
  if (silent) {
    snprintf(out, size, "The engine computer does not answer: is the ignition on?");
  } else if (answered && tried) {
    snprintf(out, size, most ? "Read through the head unit." : "Read through the car's gateway.");
  }
}

void explain(const UnitResult& result, char* out, size_t size) {
  switch (result.state) {
    case UnitResult::kNotRead:
      snprintf(out, size, "Not read yet.");
      return;
    case UnitResult::kReading:
      snprintf(out, size, "Reading...");
      return;
    case UnitResult::kClearing:
      snprintf(out, size, "Clearing...");
      return;
    case UnitResult::kNoAnswer:
      snprintf(out, size, "No answer: this car may not have it, or the ignition is off.");
      return;
    case UnitResult::kRefused:
      snprintf(out, size, "The unit refused the request (code %02X).", result.nrc);
      return;
    case UnitResult::kNoRoute:
      snprintf(out, size,
               result.most ? "Not reached through the head unit: is the ignition on?"
                           : "NBT Manager reached no gateway.");
      return;
    case UnitResult::kBusy:
      snprintf(out, size, "Another tester holds the car's gateway.");
      return;
    case UnitResult::kNotParked:
      snprintf(out, size, "Stop the car, then clear.");
      return;
    case UnitResult::kFailed:
      snprintf(out, size, "The request failed.");
      return;
    case UnitResult::kRead:
      break;
  }
  const unsigned codes = unit_codes(result);
  if (!codes) {
    snprintf(out, size, result.cleared ? "Cleared: no fault codes left." : "No fault codes.");
  } else {
    snprintf(out, size, "%u %sfault code%s: choose one for what it means.", codes,
             result.total ? "" : "OBD ", codes == 1 ? "" : "s");
  }
}

void unit_line(const Unit& unit, const UnitResult& result, char* out, size_t size) {
  char text[32];
  snprintf(out, size, "%s (%s): ", unit.name, unit.role);
  if (result.state != UnitResult::kRead || !unit_codes(result)) {
    summary(result, text, sizeof(text));
    append(out, size, text);
    return;
  }
  const int rows = code_rows(result);
  for (int row = 0; row < rows; ++row) {
    size_t i = 0;
    char code[7], item[24];
    switch (code_row(result, row, &i)) {
      case kCodeRow:
        format_code(result.codes[i].dtc, code);
        snprintf(item, sizeof(item), "%s%s %s", row ? ", " : "", code,
                 code_state(result.codes[i].status));
        break;
      case kObdRow:
        format_obd(result.obd_codes[i].code, code);
        snprintf(item, sizeof(item), "%s%s OBD", row ? ", " : "", code);
        break;
      default:  // more than it keeps
        snprintf(item, sizeof(item), "...");
        break;
    }
    // Room for this one and a "..." after it.
    if (strlen(out) + strlen(item) + 4 >= size) {
      append(out, size, "...");
      return;
    }
    append(out, size, item);
  }
}

int code_rows(const UnitResult& result) {
  if (result.state != UnitResult::kRead) return 0;
  return static_cast<int>(result.count + (result.total > result.count ? 1 : 0) + result.obd_count);
}

CodeRow code_row(const UnitResult& result, int row, size_t* index) {
  const size_t more = result.total > result.count ? 1 : 0;
  if (row < 0 || row >= code_rows(result)) return kNoRow;
  const size_t at = static_cast<size_t>(row);
  if (at < result.count) {
    *index = at;
    return kCodeRow;
  }
  if (more && at == result.count) return kMoreRow;
  *index = at - result.count - more;
  return kObdRow;
}

uint32_t code_key(const UnitResult& result, int row) {
  size_t i = 0;
  switch (code_row(result, row, &i)) {
    case kCodeRow:
      return 1u << 24 | result.codes[i].dtc;
    case kObdRow:
      return 2u << 24 | result.obd_codes[i].code;
    default:
      return 0;
  }
}

bool code_page(const Unit& unit, const UnitResult& result, int row, CodePage* out) {
  size_t i = 0;
  const CodeRow kind = code_row(result, row, &i);
  out->lines = 0;
  char code[7];
  if (kind == kCodeRow) {
    const uint8_t status = result.codes[i].status;
    format_code(result.codes[i].dtc, code);
    snprintf(out->title, sizeof(out->title), "%s - %s", unit.name, code);
    snprintf(out->state, sizeof(out->state), "%s", code_state(status));
    put(out->info, sizeof(out->info), "A BMW code, not described here: search for \"BMW %s %s\".",
        unit.name, code);
    if (status & kTestFailed) {
      add_line(out, "Failing now.");
      if (status & kConfirmed) add_line(out, "Confirmed: kept in the unit's memory.");
    } else if (status & kConfirmed) {
      add_line(out, "Not failing now: kept in memory since it failed.");
    }
    if ((status & kPending) && !(status & kConfirmed)) {
      add_line(out, "Pending: seen, not confirmed yet.");
    }
    if ((status & kFailedThisCycle) && !(status & kTestFailed)) {
      add_line(out, "Failed earlier during this drive.");
    }
    if (status & kWarningLight) add_line(out, "It asks for a warning light.");
    if ((status & kFailedSinceClear) && !(status & (kTestFailed | kConfirmed))) {
      add_line(out, "Failed since the codes were last cleared.");
    }
    if (status & kNotTestedSinceClear) {
      add_line(out, "Not fully tested since the codes were last cleared.");
    }
    if (status & kNotTestedThisCycle) add_line(out, "Not tested yet during this drive.");
    char raw[24];
    snprintf(raw, sizeof(raw), "Status byte %02X.", status);
    add_line(out, raw);
    return true;
  }
  if (kind != kObdRow) return false;
  const ObdCode& obd = result.obd_codes[i];
  format_obd(obd.code, code);
  snprintf(out->title, sizeof(out->title), "%s - %s", unit.name, code);
  obd_state(obd.kinds, out->state, sizeof(out->state));
  const ObdEntry* entry = obd_lookup(obd.code);
  if (entry) {
    put(out->info, sizeof(out->info), "%s", obd_title(*entry));
  } else {
    put(out->info, sizeof(out->info),
        "A code of the car's maker, not described here: search for \"BMW %s\".", code);
  }
  if (obd.kinds & kObdStored) add_line(out, "Stored: confirmed by the unit.");
  if (obd.kinds & kObdPending) add_line(out, "Pending: seen once, not confirmed yet.");
  if (obd.kinds & kObdPermanent) {
    add_line(out, "Permanent: clearing keeps it until the unit sees the repair work.");
  }
  for (const char* cause = entry ? obd_causes(*entry) : ""; *cause;) {
    const size_t length = strcspn(cause, "\n");
    char line[kLineMax];
    put(line, sizeof(line), "Likely cause: %.*s", static_cast<int>(length), cause);
    add_line(out, line);
    cause += length + (cause[length] ? 1 : 0);
  }
  if (entry && entry->mil) add_line(out, "Usually turns the engine warning light on.");
  return true;
}

void code_text(const UnitResult& result, int row, char* out, size_t size, char* causes,
               size_t causes_size) {
  size_t i = 0;
  char code[7], note[40];
  causes[0] = 0;
  switch (code_row(result, row, &i)) {
    case kCodeRow:
      format_code(result.codes[i].dtc, code);
      code_note(result.codes[i].status, note, sizeof(note));
      snprintf(out, size, "%s %s%s%s", code, code_state(result.codes[i].status),
               note[0] ? ", " : "", note);
      return;
    case kMoreRow:
      snprintf(out, size, "and %u more", static_cast<unsigned>(result.total - result.count));
      return;
    case kObdRow: {
      const ObdCode& obd = result.obd_codes[i];
      const ObdEntry* entry = obd_lookup(obd.code);
      format_obd(obd.code, code);
      obd_state(obd.kinds, note, sizeof(note));
      put(out, size, "%s %s: %s", code, note,
          entry ? obd_title(*entry) : "a code of the car's maker");
      if (!entry || !*obd_causes(*entry)) return;
      char list[256];  // the causes, "; " between them
      size_t n = 0;
      for (const char* c = obd_causes(*entry); *c && n + 3 < sizeof(list); ++c) {
        if (*c == '\n') list[n++] = ';';
        list[n++] = *c == '\n' ? ' ' : *c;
      }
      list[n] = 0;
      put(causes, causes_size, "Likely: %s", list);
      return;
    }
    case kNoRow:
      break;
  }
  out[0] = 0;
}

}  // namespace diagnostics
