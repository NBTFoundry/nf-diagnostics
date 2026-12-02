// SPDX-License-Identifier: MPL-2.0
#include "units.hpp"
#include "i18n.hpp"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "fault_text.hpp"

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

// Truncation always ends before a UTF-8 code point, including before dots.
void finish_utf8(char* text, size_t at, bool dots) {
  while (at && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80) --at;
  if (dots)
    memcpy(text + at, "...", 4);
  else
    text[at] = 0;
}
void append(char* out, size_t size, const char* text) {
  const size_t used = strlen(out);
  if (used + 1 >= size) return;
  const int n = snprintf(out + used, size - used, "%s", text);
  if (n >= 0 && static_cast<size_t>(n) >= size - used) {
    // snprintf already wrote a terminator. Inspect the first excluded byte
    // in the source to determine whether its preceding bytes are incomplete.
    size_t kept = size - used - 1;
    while (kept && (static_cast<unsigned char>(text[kept]) & 0xC0) == 0x80) --kept;
    out[used + kept] = 0;
  }
}

/* snprintf, ending with "..." when the text does not fit. */
void put(char* out, size_t size, const char* format, ...) {
  va_list args;
  va_start(args, format);
  const int n = vsnprintf(out, size, tr(format), args);
  va_end(args);
  if (n >= 0 && static_cast<size_t>(n) >= size && size > 4) finish_utf8(out, size - 4, true);
}

/* Codes a unit has: its own, or when it lists none, its OBD codes (the same
 * faults are usually in both). */
unsigned unit_codes(const UnitResult& result) {
  return static_cast<unsigned>(result.total ? result.total : result.obd_count);
}

void obd_state(uint8_t kinds, char* out, size_t size) {
  char text[64];
  obd_kinds(kinds, text, sizeof(text));
  format_text(out, size, "OBD %s", text);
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
  format_text(out, 7, "%06X", static_cast<unsigned>(dtc & 0xFFFFFFu));
}

const char* code_state(uint8_t status) {
  return status & kTestFailed ? tr("active") : status & kConfirmed ? tr("stored") : tr("pending");
}

bool network_code(uint32_t dtc) {
  return dtc >= 0xC90000u && dtc <= 0xEFFFFFu;
}

namespace {

struct CodeRange {
  uint32_t first, last;
  const char* category;
};

/* How the engine computers (DME, petrol) group their codes: each range held
 * one kind of fault in nearly every engine computer. */
const CodeRange kEngineRanges[] = {
    {0x101000, 0x102FFF, "air intake (throttle, air mass)"},
    {0x103000, 0x103FFF, "accelerator pedal"},
    {0x104000, 0x104FFF, "air intake (throttle, air mass)"},
    {0x105000, 0x105FFF, "engine computer (internal, ambient pressure)"},
    {0x107000, 0x108FFF, "air intake and boost"},
    {0x109000, 0x10AFFF, "cooling (coolant temperature)"},
    {0x10B000, 0x10BFFF, "temperature sensors (intake, outside air)"},
    {0x110000, 0x112FFF, "fuel system"},
    {0x117000, 0x117FFF, "fuel system"},
    {0x118000, 0x118FFF, "mixture control"},
    {0x119000, 0x11CFFF, "fuel system"},
    {0x120000, 0x123FFF, "air intake and boost"},
    {0x128000, 0x12BFFF, "exhaust (oxygen sensors, catalytic converter)"},
    {0x130000, 0x136FFF, "valve timing (VANOS, Valvetronic, camshafts)"},
    {0x140000, 0x140FFF, "ignition and misfires"},
    {0x144000, 0x144FFF, "injection and ignition of one cylinder"},
    {0x150000, 0x15FFFF, "ignition and misfires"},
    {0x160000, 0x160FFF, "crankshaft sensor"},
    {0x164000, 0x164FFF, "valve timing (VANOS, Valvetronic, camshafts)"},
    {0x168000, 0x168FFF, "ignition and misfires"},
    {0x180000, 0x180FFF, "exhaust (oxygen sensors, catalytic converter)"},
    {0x190000, 0x190FFF, "fuel tank venting"},
    {0x191000, 0x195FFF, "fuel system"},
    {0x1B0000, 0x1B0FFF, "vehicle speed signal"},
    {0x1B2000, 0x1B2FFF, "immobiliser and coding"},
    {0x1B5000, 0x1B5FFF, "ignition-on power supply"},
    {0x1B9000, 0x1B9FFF, "engine-off timer"},
    {0x1BC000, 0x1BCFFF, "gear and clutch sensors"},
    {0x1BD000, 0x1BDFFF, "wheel speed sensors"},
    {0x1C0000, 0x1C4FFF, "engine oil (pressure, level, temperature)"},
    {0x1D2000, 0x1D2FFF, "thermostat"},
    {0x1E0000, 0x1E0FFF, "idle speed"},
    {0x1F5000, 0x1F5FFF, "engine computer temperature"},
};

}  // namespace

const char* code_category(const Unit& unit, uint32_t dtc) {
  if (network_code(dtc)) return tr("network fault");
  if (dtc >= 0x020000u && dtc <= 0x02FFFFu) return tr("the unit itself (coding, memory, supply)");
  if (unit.address != 0x12 && unit.address != 0x13) return NULL;
  for (size_t i = 0; i < sizeof(kEngineRanges) / sizeof(kEngineRanges[0]); ++i) {
    if (dtc >= kEngineRanges[i].first && dtc <= kEngineRanges[i].last) {
      return tr(kEngineRanges[i].category);
    }
  }
  return NULL;
}

void code_note(const Unit& unit, const Code& code, char* out, size_t size) {
  const uint8_t status = code.status;
  out[0] = 0;
  const char* title = fault_title(unit.address, code.dtc);
  if (title) {
    append(out, size, title);
  } else {
    const char* category = code_category(unit, code.dtc);
    if (category) append(out, size, category);
  }
  if (status & kWarningLight)
    append(out, size, out[0] ? tr(", warning light on") : tr("warning light on"));
  if ((status & kFailedThisCycle) && !(status & kTestFailed)) {
    append(out, size, out[0] ? tr(", failed this drive") : tr("failed this drive"));
  }
}

void summary(const UnitResult& result, char* out, size_t size) {
  switch (result.state) {
    case UnitResult::kNotRead:
      format_text(out, size, tr("not read"));
      return;
    case UnitResult::kReading:
      format_text(out, size, tr("reading..."));
      return;
    case UnitResult::kClearing:
      format_text(out, size, tr("clearing..."));
      return;
    case UnitResult::kNoAnswer:
      format_text(out, size, tr("no answer"));
      return;
    case UnitResult::kRefused:
      format_text(out, size, tr("refused (%02X)"), result.nrc);
      return;
    case UnitResult::kNoRoute:
      format_text(out, size, result.most ? tr("not reached") : tr("no gateway"));
      return;
    case UnitResult::kBusy:
      format_text(out, size, tr("gateway busy"));
      return;
    case UnitResult::kNotParked:
      format_text(out, size, tr("stop the car to clear"));
      return;
    case UnitResult::kFailed:
      format_text(out, size, tr("failed"));
      return;
    case UnitResult::kRead:
      break;
  }
  if (!result.total && result.obd_count) {
    format_text(out, size, trn(tr("%u OBD code"), tr("%u OBD codes"), result.obd_count),
                static_cast<unsigned>(result.obd_count));
  } else if (!result.total) {
    format_text(out, size, result.cleared ? tr("cleared, no codes") : tr("no codes"));
  } else {
    format_text(out, size, trn(tr("%u code"), tr("%u codes"), result.total),
                static_cast<unsigned>(result.total));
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
    format_text(out, size, brief ? tr("Reading...") : tr("Reading the car..."));
  } else if (codes) {
    if (brief) {
      format_text(out, size, trn(tr("%u fault code"), tr("%u fault codes"), codes), codes);
    } else {
      format_text(
          out, size,
          codes == 1
              ? trn(tr("%u fault code in %u unit."), tr("%u fault code in %u units."), units)
              : trn(tr("%u fault codes in %u unit."), tr("%u fault codes in %u units."), units),
          codes, units);
    }
  } else if (read) {
    format_text(out, size, brief ? tr("No fault codes") : tr("No fault codes."));
  } else if (failed && unrouted == failed) {
    format_text(out, size, brief ? tr("No gateway") : tr("No gateway reached."));
  } else if (failed) {
    format_text(out, size, brief ? tr("No answer") : tr("No unit answered."));
  } else {
    format_text(out, size, brief ? tr("Not read") : tr("Not read yet."));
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
    format_text(out, size, tr("The engine computer does not answer: is the ignition on?"));
  } else if (answered && tried) {
    format_text(out, size,
                most ? tr("Read through the head unit.") : tr("Read through the car's gateway."));
  }
}

void explain(const UnitResult& result, char* out, size_t size) {
  switch (result.state) {
    case UnitResult::kNotRead:
      format_text(out, size, tr("Not read yet."));
      return;
    case UnitResult::kReading:
      format_text(out, size, tr("Reading..."));
      return;
    case UnitResult::kClearing:
      format_text(out, size, tr("Clearing..."));
      return;
    case UnitResult::kNoAnswer:
      format_text(out, size, tr("No answer: this car may not have it, or the ignition is off."));
      return;
    case UnitResult::kRefused:
      format_text(out, size, tr("The unit refused the request (code %02X)."), result.nrc);
      return;
    case UnitResult::kNoRoute:
      format_text(out, size,
                  result.most ? tr("Not reached through the head unit: is the ignition on?")
                              : tr("NBT Manager reached no gateway."));
      return;
    case UnitResult::kBusy:
      format_text(out, size, tr("Another tester holds the car's gateway."));
      return;
    case UnitResult::kNotParked:
      format_text(out, size, tr("Stop the car, then clear."));
      return;
    case UnitResult::kFailed:
      format_text(out, size, tr("The request failed."));
      return;
    case UnitResult::kRead:
      break;
  }
  const unsigned codes = unit_codes(result);
  if (!codes) {
    format_text(out, size,
                result.cleared ? tr("Cleared: no fault codes left.") : tr("No fault codes."));
  } else {
    format_text(out, size,
                result.total ? trn(tr("%u fault code: choose one for what it means."),
                                   tr("%u fault codes: choose one for what it means."), codes)
                             : trn(tr("%u OBD fault code: choose one for what it means."),
                                   tr("%u OBD fault codes: choose one for what it means."), codes),
                codes);
  }
}

void unit_line(const Unit& unit, const UnitResult& result, char* out, size_t size) {
  char text[64];
  format_text(out, size, "%s (%s): ", unit.name, tr(unit.role));
  if (result.state != UnitResult::kRead || !unit_codes(result)) {
    summary(result, text, sizeof(text));
    append(out, size, text);
    return;
  }
  const int rows = code_rows(result);
  for (int row = 0; row < rows; ++row) {
    size_t i = 0;
    char code[7], item[64];
    switch (code_row(result, row, &i)) {
      case kCodeRow:
        format_code(result.codes[i].dtc, code);
        format_text(item, sizeof(item), "%s%s %s", row ? ", " : "", code,
                    code_state(result.codes[i].status));
        break;
      case kObdRow:
        format_obd(result.obd_codes[i].code, code);
        format_text(item, sizeof(item), "%s%s OBD", row ? ", " : "", code);
        break;
      default:  // more than it keeps
        format_text(item, sizeof(item), "...");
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

void clear_details(CodeDetails* details) {
  memset(details, 0, sizeof(*details));
  details->occurrences = details->healing = details->fault_class = -1;
  details->km_first = details->km_last = -1;
}

namespace {

/* The length of an extended data record's value, or 0 when unknown. */
size_t extended_length(uint8_t record) {
  switch (record) {
    case 0x01:  // condition byte
    case 0x02:  // occurrences
    case 0x03:  // healing counter
      return 1;
    case 0x91:
      return 4;
    case 0x93:
      return 2;
    default:
      return 0;
  }
}

/* The length of a snapshot identifier's value, or 0 when it is the unit's own. */
size_t snapshot_length(uint16_t id) {
  switch (id) {
    case 0x1731:  // fault class
    case 0x1750:
      return 1;
    case 0x1700:  // mileage
    case 0x1702:  // OBD code
    case 0x1751:
      return 3;
    case 0x1701:  // time
    case 0x1768:
      return 4;
    case 0x1769:
      return 6;
    default:
      return 0;
  }
}

uint32_t be(const uint8_t* p, size_t n) {
  uint32_t value = 0;
  for (size_t i = 0; i < n; ++i) value = value << 8 | p[i];
  return value;
}

/* The same code's answer to 19 <report>: its records start at 6. */
bool same_code(const uint8_t* answer, size_t size, uint8_t report, const CodeDetails& details) {
  return answer && size >= 6 && answer[0] == 0x59 && answer[1] == report &&
         be(answer + 2, 3) == (details.dtc & 0xFFFFFFu);
}

/* Mileage grouping follows the selected UI language. */
void format_km(long km, char* out, size_t size) {
  const char* language = ui_language();
  const char* group =
      !strcmp(language, "fr")                                                           ? " "
      : (!strcmp(language, "de") || !strcmp(language, "it") || !strcmp(language, "es")) ? "."
                                                                                        : ",";
  if (km >= 1000000) {
    format_text(out, size, "%ld%s%03ld%s%03ld", km / 1000000, group, km / 1000 % 1000, group,
                km % 1000);
  } else if (km >= 1000) {
    format_text(out, size, "%ld%s%03ld", km / 1000, group, km % 1000);
  } else {
    format_text(out, size, "%ld", km);
  }
}

/* The likeliest causes of `entry`, a row each. */
void add_causes(CodePage* out, const ObdEntry* entry) {
  for (const char* cause = entry ? obd_causes(*entry) : ""; *cause;) {
    const size_t length = strcspn(cause, "\n");
    char line[kLineMax];
    put(line, sizeof(line), tr("Likely cause: %.*s"), static_cast<int>(length), cause);
    add_line(out, line);
    cause += length + (cause[length] ? 1 : 0);
  }
}

/* What the unit keeps of its code; its OBD code, when it has one with a
 * text, describes it in `out->info`. */
void add_details(CodePage* out, const CodeDetails& details, bool has_title) {
  char line[kLineMax], first[32], last[32];
  if (details.state == CodeDetails::kReading)
    add_line(out, tr("Reading what the unit keeps of it..."));
  if (details.state != CodeDetails::kRead) return;
  if (details.occurrences >= 0) {
    put(line, sizeof(line),
        details.occurrences >= 255 ? tr("Seen %d times or more.")
        : details.occurrences == 1 ? tr("Seen %d time.")
                                   : tr("Seen %d times."),
        details.occurrences);
    add_line(out, line);
  }
  format_km(details.km_first, first, sizeof(first));
  format_km(details.km_last, last, sizeof(last));
  if (details.km_first >= 0 && details.km_last > details.km_first) {
    put(line, sizeof(line), tr("First seen at %s km, last at %s km."), first, last);
    add_line(out, line);
  } else if (details.km_first >= 0) {
    put(line, sizeof(line), tr("Seen at %s km."), first);
    add_line(out, line);
  }
  // Flags: 1 next service, 2 next stop, 4 at once (an engine computer gave 6).
  if (details.fault_class > 0 && (details.fault_class & 4)) {
    add_line(out, tr("BMW: have it checked at once."));
  } else if (details.fault_class > 0 && (details.fault_class & 2)) {
    add_line(out, tr("BMW: have it checked at the next stop."));
  } else if (details.fault_class > 0 && (details.fault_class & 1)) {
    add_line(out, tr("BMW: have it checked at the next service."));
  }
  const uint16_t obd = sae_code(details.sae);
  if (obd) {
    char code[6];
    format_obd(obd, code);
    const ObdEntry* entry = obd_lookup(obd);
    if (entry) {
      if (has_title) {
        put(line, sizeof(line), "%s (OBD %s)", obd_title(*entry), code);
        add_line(out, line);
      } else {
        put(out->info, sizeof(out->info), "%s (OBD %s)", obd_title(*entry), code);
      }
      add_causes(out, entry);
    } else {
      put(line, sizeof(line), tr("OBD code %s."), code);
      add_line(out, line);
    }
  }
}

}  // namespace

bool parse_extended(const uint8_t* answer, size_t size, CodeDetails* details) {
  if (!same_code(answer, size, 0x06, *details)) return false;
  for (size_t at = 6; at < size;) {
    const uint8_t record = answer[at];
    const size_t length = extended_length(record);
    if (!length || at + 1 + length > size) break;
    if (record == 0x02) details->occurrences = answer[at + 1];
    if (record == 0x03) details->healing = answer[at + 1];
    at += 1 + length;
  }
  return true;
}

bool parse_snapshot(const uint8_t* answer, size_t size, CodeDetails* details, bool* complete) {
  *complete = false;
  if (!same_code(answer, size, 0x04, *details)) return false;
  size_t at = 6;
  while (at + 2 <= size) {
    const unsigned ids = answer[at + 1];
    at += 2;  // the record's number and its identifier count
    for (unsigned n = 0; n < ids; ++n) {
      if (at + 2 > size) return true;
      const uint16_t id = static_cast<uint16_t>(answer[at] << 8 | answer[at + 1]);
      const size_t length = snapshot_length(id);
      if (!length || at + 2 + length > size) return true;  // the unit's own: its length unknown
      const uint32_t value = be(answer + at + 2, length);
      if (id == 0x1700 && value != 0xFFFFFFu) {
        const long km = static_cast<long>(value);
        if (details->km_first < 0 || km < details->km_first) details->km_first = km;
        if (km > details->km_last) details->km_last = km;
      }
      if (id == 0x1702 && value && value != 0xFFFFFFu && !details->sae) details->sae = value;
      if (id == 0x1731 && value != 0xFF) {  // flags: every record's together
        details->fault_class =
            static_cast<int>(value) | (details->fault_class > 0 ? details->fault_class : 0);
      }
      at += 2 + length;
    }
  }
  *complete = at == size;
  return true;
}

uint16_t sae_code(uint32_t value) {
  // Its OBD code in two bytes; with a failure type byte after it when the
  // top byte is used.
  if (!value || value == 0xFFFFFFu) return 0;
  return static_cast<uint16_t>(value & 0xFF0000u ? value >> 8 : value);
}

bool code_page(const Unit& unit, const UnitResult& result, int row, const CodeDetails* details,
               CodePage* out) {
  size_t i = 0;
  const CodeRow kind = code_row(result, row, &i);
  out->lines = 0;
  char code[7];
  if (kind == kCodeRow) {
    const uint8_t status = result.codes[i].status;
    format_code(result.codes[i].dtc, code);
    format_text(out->title, sizeof(out->title), "%s - %s", unit.name, code);
    format_text(out->state, sizeof(out->state), "%s", code_state(status));
    const char* title = fault_title(unit.address, result.codes[i].dtc);
    const char* category = code_category(unit, result.codes[i].dtc);
    if (title) {
      put(out->info, sizeof(out->info), "%s", title);
      if (network_code(result.codes[i].dtc)) {
        add_line(out, tr("A signal from another unit was missing or invalid."));
      } else if (category) {
        char line[kLineMax];
        put(line, sizeof(line), tr("Type: %s."), category);
        add_line(out, line);
      }
    } else if (network_code(result.codes[i].dtc)) {
      put(out->info, sizeof(out->info),
          tr("Network fault: a signal from another unit was missing or invalid."));
      add_line(out, tr("Often follows another unit's fault or low battery voltage."));
      char search[kLineMax];
      put(search, sizeof(search), tr("Its exact signal: search for \"BMW %s %s\"."), unit.name,
          code);
      add_line(out, search);
    } else if (category) {
      put(out->info, sizeof(out->info), tr("Type: %s."), category);
      char search[kLineMax];
      put(search, sizeof(search), tr("Its exact meaning: search for \"BMW %s %s\"."), unit.name,
          code);
      add_line(out, search);
    } else {
      put(out->info, sizeof(out->info),
          tr("A BMW code, not described here: search for \"BMW %s %s\"."), unit.name, code);
    }
    if (details && details->unit == static_cast<unsigned>(&unit - kUnits) &&
        details->dtc == result.codes[i].dtc) {
      add_details(out, *details, title != NULL);
    }
    if (status & kTestFailed) {
      add_line(out, tr("Failing now."));
      if (status & kConfirmed) add_line(out, tr("Confirmed: kept in the unit's memory."));
    } else if (status & kConfirmed) {
      add_line(out, tr("Not failing now: kept in memory since it failed."));
    }
    if ((status & kPending) && !(status & kConfirmed)) {
      add_line(out, tr("Pending: seen, not confirmed yet."));
    }
    if ((status & kFailedThisCycle) && !(status & kTestFailed)) {
      add_line(out, tr("Failed earlier during this drive."));
    }
    if (status & kWarningLight) add_line(out, tr("It asks for a warning light."));
    if ((status & kFailedSinceClear) && !(status & (kTestFailed | kConfirmed))) {
      add_line(out, tr("Failed since the codes were last cleared."));
    }
    if (status & kNotTestedSinceClear) {
      add_line(out, tr("Not fully tested since the codes were last cleared."));
    }
    if (status & kNotTestedThisCycle) add_line(out, tr("Not tested yet during this drive."));
    char raw[24];
    format_text(raw, sizeof(raw), tr("Status byte %02X."), status);
    add_line(out, raw);
    return true;
  }
  if (kind != kObdRow) return false;
  const ObdCode& obd = result.obd_codes[i];
  format_obd(obd.code, code);
  format_text(out->title, sizeof(out->title), "%s - %s", unit.name, code);
  obd_state(obd.kinds, out->state, sizeof(out->state));
  const ObdEntry* entry = obd_lookup(obd.code);
  if (entry) {
    put(out->info, sizeof(out->info), "%s", obd_title(*entry));
  } else {
    put(out->info, sizeof(out->info),
        tr("A code of the car's maker, not described here: search for \"BMW %s\"."), code);
  }
  if (obd.kinds & kObdStored) add_line(out, tr("Stored: confirmed by the unit."));
  if (obd.kinds & kObdPending) add_line(out, tr("Pending: seen once, not confirmed yet."));
  if (obd.kinds & kObdPermanent) {
    add_line(out, tr("Permanent: clearing keeps it until the unit sees the repair work."));
  }
  add_causes(out, entry);
  if (entry && entry->mil) add_line(out, tr("Usually turns the engine warning light on."));
  return true;
}

bool code_search(const Unit& unit, const UnitResult& result, int row, char* out, size_t size) {
  size_t i = 0;
  char code[7];
  switch (code_row(result, row, &i)) {
    case kCodeRow:
      format_code(result.codes[i].dtc, code);
      put(out, size, "BMW %s %s", unit.name, code);
      return true;
    case kObdRow:
      format_obd(result.obd_codes[i].code, code);
      put(out, size, "BMW %s", code);
      return true;
    default:
      if (size) out[0] = 0;
      return false;
  }
}

void code_text(const Unit& unit, const UnitResult& result, int row, char* out, size_t size,
               char* causes, size_t causes_size) {
  size_t i = 0;
  char code[7], note[384];
  causes[0] = 0;
  switch (code_row(result, row, &i)) {
    case kCodeRow:
      format_code(result.codes[i].dtc, code);
      code_note(unit, result.codes[i], note, sizeof(note));
      put(out, size, "%s %s%s%s", code, code_state(result.codes[i].status), note[0] ? ", " : "",
          note);
      return;
    case kMoreRow:
      format_text(out, size, tr("and %u more"), static_cast<unsigned>(result.total - result.count));
      return;
    case kObdRow: {
      const ObdCode& obd = result.obd_codes[i];
      const ObdEntry* entry = obd_lookup(obd.code);
      format_obd(obd.code, code);
      obd_state(obd.kinds, note, sizeof(note));
      put(out, size, "%s %s: %s", code, note,
          entry ? obd_title(*entry) : tr("a code of the car's maker"));
      if (!entry || !*obd_causes(*entry)) return;
      char list[256];  // the causes, "; " between them
      size_t n = 0;
      for (const char* c = obd_causes(*entry); *c && n + 3 < sizeof(list); ++c) {
        if (*c == '\n') list[n++] = ';';
        list[n++] = *c == '\n' ? ' ' : *c;
      }
      list[n] = 0;
      put(causes, causes_size, tr("Likely: %s"), list);
      return;
    }
    case kNoRow:
      break;
  }
  out[0] = 0;
}

}  // namespace diagnostics
