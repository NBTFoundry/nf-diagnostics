// SPDX-License-Identifier: MPL-2.0
#include "units.hpp"
#include "i18n.hpp"

#include <stdio.h>
#include <string.h>

#include "fault_text.hpp"
#include "nbt/ui/kit_text.hpp"

namespace diagnostics {

/* Their usual addresses on F-series cars, behind the gateway; a car without
 * one gives no answer there. HKFM, the tailgate module, is 0x0D on F and
 * G-series cars alike, in each of its generations (HKFM to HKFM3). */
const Unit kUnits[kUnitCount] = {
    {0x12, "DME", T_ROLE_ENGINE, true},     {0x13, "DME2", T_ROLE_SECOND_ENGINE, true},
    {0x18, "EGS", T_ROLE_GEARBOX, true},    {0x19, "VTG", T_ROLE_TRANSFER_CASE, false},
    {0x29, "DSC", T_ROLE_STABILITY, false}, {0x01, "ACSM", T_ROLE_AIRBAGS, false},
    {0x30, "EPS", T_ROLE_STEERING, false},  {0x40, "BDC", T_ROLE_BODY, false},
    {0x0D, "HKFM", T_ROLE_TAILGATE, false},
};

namespace {

// UDS status bits (ISO 14229-1); a read keeps test failed, pending, confirmed
// (kFaultMask).
const uint8_t kTestFailed = 0x01, kFailedThisCycle = 0x02, kPending = 0x04, kConfirmed = 0x08,
              kNotTestedSinceClear = 0x10, kFailedSinceClear = 0x20, kNotTestedThisCycle = 0x40,
              kWarningLight = 0x80;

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

/* Codes a unit has: its own, or when it lists none, its OBD codes (the same
 * faults are usually in both). */
unsigned unit_codes(const UnitResult& result) {
  return static_cast<unsigned>(result.total ? result.total : result.obd_count);
}

void obd_state(uint8_t kinds, char* out, size_t size) {
  char text[64];
  obd_kinds(kinds, text, sizeof(text));
  putf(out, size, "OBD %s", text);
}

void add_line(CodePage* page, const char* text) {
  if (page->lines < kPageLines) fit(page->line[page->lines++], kLineMax, text);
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
  return tr(status & kTestFailed  ? T_STATE_ACTIVE
            : status & kConfirmed ? T_STATE_STORED
                                  : T_STATE_PENDING);
}

bool network_code(uint32_t dtc) {
  return dtc >= 0xC90000u && dtc <= 0xEFFFFFu;
}

namespace {

struct CodeRange {
  uint32_t first, last;
  TextId category;
};

/* How the engine computers (DME, petrol) group their codes: each range held
 * one kind of fault in nearly every engine computer. */
const CodeRange kEngineRanges[] = {
    {0x101000, 0x102FFF, T_KIND_AIR_INTAKE},
    {0x103000, 0x103FFF, T_KIND_PEDAL},
    {0x104000, 0x104FFF, T_KIND_AIR_INTAKE},
    {0x105000, 0x105FFF, T_KIND_ENGINE_COMPUTER},
    {0x107000, 0x108FFF, T_KIND_BOOST},
    {0x109000, 0x10AFFF, T_KIND_COOLING},
    {0x10B000, 0x10BFFF, T_KIND_TEMPERATURE},
    {0x110000, 0x112FFF, T_KIND_FUEL},
    {0x117000, 0x117FFF, T_KIND_FUEL},
    {0x118000, 0x118FFF, T_KIND_MIXTURE},
    {0x119000, 0x11CFFF, T_KIND_FUEL},
    {0x120000, 0x123FFF, T_KIND_BOOST},
    {0x128000, 0x12BFFF, T_KIND_EXHAUST},
    {0x130000, 0x136FFF, T_KIND_VALVE_TIMING},
    {0x140000, 0x140FFF, T_KIND_IGNITION},
    {0x144000, 0x144FFF, T_KIND_CYLINDER},
    {0x150000, 0x15FFFF, T_KIND_IGNITION},
    {0x160000, 0x160FFF, T_KIND_CRANKSHAFT},
    {0x164000, 0x164FFF, T_KIND_VALVE_TIMING},
    {0x168000, 0x168FFF, T_KIND_IGNITION},
    {0x180000, 0x180FFF, T_KIND_EXHAUST},
    {0x190000, 0x190FFF, T_KIND_TANK_VENTING},
    {0x191000, 0x195FFF, T_KIND_FUEL},
    {0x1B0000, 0x1B0FFF, T_KIND_SPEED_SIGNAL},
    {0x1B2000, 0x1B2FFF, T_KIND_IMMOBILISER},
    {0x1B5000, 0x1B5FFF, T_KIND_POWER_SUPPLY},
    {0x1B9000, 0x1B9FFF, T_KIND_ENGINE_OFF_TIMER},
    {0x1BC000, 0x1BCFFF, T_KIND_GEAR_SENSORS},
    {0x1BD000, 0x1BDFFF, T_KIND_WHEEL_SPEED},
    {0x1C0000, 0x1C4FFF, T_KIND_OIL},
    {0x1D2000, 0x1D2FFF, T_KIND_THERMOSTAT},
    {0x1E0000, 0x1E0FFF, T_KIND_IDLE},
    {0x1F5000, 0x1F5FFF, T_KIND_ENGINE_COMPUTER_TEMPERATURE},
};

}  // namespace

namespace {

/* A code's title from the catalogues; while they are still read (the first
 * seconds after a start), the kit's "Loading" in its place: the title, or
 * what stands for a code without one, follows once they are there. */
const char* title_of(const Unit& unit, uint32_t dtc) {
  const char* title = fault_title(unit.address, dtc);
  if (!title && fault_text_loading()) title = nbt::ui::kit::word(nbt::ui::kit::K_LOADING);
  return title;
}

}  // namespace

const char* code_category(const Unit& unit, uint32_t dtc) {
  if (network_code(dtc)) return tr(T_KIND_NETWORK);
  if (dtc >= 0x020000u && dtc <= 0x02FFFFu) return tr(T_KIND_UNIT);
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
  const char* title = title_of(unit, code.dtc);
  if (title) {
    append(out, size, title);
  } else {
    const char* category = code_category(unit, code.dtc);
    if (category) append(out, size, category);
  }
  if (status & kWarningLight) {
    append(out, size, tr(out[0] ? T_NOTE_WARNING_LIGHT_AFTER : T_NOTE_WARNING_LIGHT));
  }
  if ((status & kFailedThisCycle) && !(status & kTestFailed)) {
    append(out, size, tr(out[0] ? T_NOTE_FAILED_THIS_DRIVE_AFTER : T_NOTE_FAILED_THIS_DRIVE));
  }
}

namespace {

/* A byte as two hexadecimal digits: a negative answer's code, a status. */
void hex_byte(uint8_t value, char out[3]) {
  snprintf(out, 3, "%02X", value);
}

/* What the units' states add up to. */
struct Totals {
  unsigned codes, units, read, failed, unrouted;
};

Totals totals(const UnitResult* results) {
  Totals t = {0, 0, 0, 0, 0};
  for (unsigned i = 0; i < kUnitCount; ++i) {
    const UnitResult::State state = results[i].state;
    if (state == UnitResult::kRead) {
      ++t.read;
      t.codes += unit_codes(results[i]);
      t.units += unit_codes(results[i]) ? 1u : 0u;
    } else if (state != UnitResult::kNotRead && state != UnitResult::kReading &&
               state != UnitResult::kClearing) {
      ++t.failed;
      t.unrouted += state == UnitResult::kNoRoute ? 1u : 0u;
    }
  }
  return t;
}

}  // namespace

void summary(const UnitResult& result, char* out, size_t size) {
  char nrc[3];
  switch (result.state) {
    case UnitResult::kNotRead:
      put(out, size, tr(T_SUMMARY_NOT_READ));
      return;
    case UnitResult::kReading:
      put(out, size, tr(T_SUMMARY_READING));
      return;
    case UnitResult::kClearing:
      put(out, size, tr(T_SUMMARY_CLEARING));
      return;
    case UnitResult::kNoAnswer:
      put(out, size, tr(T_SUMMARY_NO_ANSWER));
      return;
    case UnitResult::kRefused:
      hex_byte(result.nrc, nrc);
      put(out, size, tr(T_SUMMARY_REFUSED), nrc);
      return;
    case UnitResult::kNoRoute:
      put(out, size, tr(result.most ? T_SUMMARY_NOT_REACHED : T_SUMMARY_NO_GATEWAY));
      return;
    case UnitResult::kBusy:
      put(out, size, tr(T_SUMMARY_GATEWAY_BUSY));
      return;
    case UnitResult::kNotParked:
      put(out, size, tr(T_SUMMARY_NOT_PARKED));
      return;
    case UnitResult::kFailed:
      put(out, size, tr(T_SUMMARY_FAILED));
      return;
    case UnitResult::kRead:
      break;
  }
  if (!result.total && result.obd_count) {
    put_number(out, size, tr(plural(result.obd_count, T_SUMMARY_OBD_CODE, T_SUMMARY_OBD_CODES)),
               static_cast<long>(result.obd_count));
  } else if (!result.total) {
    put(out, size, tr(result.cleared ? T_SUMMARY_CLEARED : T_SUMMARY_NO_CODES));
  } else {
    put_number(out, size, tr(plural(result.total, T_SUMMARY_CODE, T_SUMMARY_CODES)),
               static_cast<long>(result.total));
  }
}

void overall(const UnitResult* results, bool busy, char* out, size_t size) {
  const Totals t = totals(results);
  if (busy) {
    put(out, size, tr(T_OVERALL_READING));
  } else if (t.codes) {
    const TextId text = t.codes == 1 ? plural(t.units, T_OVERALL_CODE_UNIT, T_OVERALL_CODE_UNITS)
                                     : plural(t.units, T_OVERALL_CODES_UNIT, T_OVERALL_CODES_UNITS);
    put_numbers(out, size, tr(text), t.codes, t.units);
  } else if (t.read) {
    put(out, size, tr(T_NO_FAULT_CODES));
  } else if (t.failed && t.unrouted == t.failed) {
    put(out, size, tr(T_OVERALL_NO_GATEWAY));
  } else if (t.failed) {
    put(out, size, tr(T_OVERALL_NO_ANSWER));
  } else {
    put(out, size, tr(T_NOT_READ_YET));
  }
}

void status_line(const UnitResult* results, bool busy, char* out, size_t size) {
  const Totals t = totals(results);
  if (busy) {
    snprintf(out, size, "Reading...");
  } else if (t.codes) {
    snprintf(out, size, t.codes == 1 ? "%u fault code" : "%u fault codes", t.codes);
  } else if (t.read) {
    snprintf(out, size, "No fault codes");
  } else if (t.failed && t.unrouted == t.failed) {
    snprintf(out, size, "No gateway");
  } else if (t.failed) {
    snprintf(out, size, "No answer");
  } else {
    snprintf(out, size, "Not read");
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
    put(out, size, tr(T_ADVICE_IGNITION));
  } else if (answered && tried) {
    put(out, size, tr(most ? T_ADVICE_HEAD_UNIT : T_ADVICE_GATEWAY));
  }
}

void explain(const UnitResult& result, char* out, size_t size) {
  char nrc[3];
  switch (result.state) {
    case UnitResult::kNotRead:
      put(out, size, tr(T_NOT_READ_YET));
      return;
    case UnitResult::kReading:
      put(out, size, tr(T_EXPLAIN_READING));
      return;
    case UnitResult::kClearing:
      put(out, size, tr(T_EXPLAIN_CLEARING));
      return;
    case UnitResult::kNoAnswer:
      put(out, size, tr(T_EXPLAIN_NO_ANSWER));
      return;
    case UnitResult::kRefused:
      hex_byte(result.nrc, nrc);
      put(out, size, tr(T_EXPLAIN_REFUSED), nrc);
      return;
    case UnitResult::kNoRoute:
      put(out, size, tr(result.most ? T_EXPLAIN_NOT_REACHED : T_EXPLAIN_NO_GATEWAY));
      return;
    case UnitResult::kBusy:
      put(out, size, tr(T_EXPLAIN_GATEWAY_BUSY));
      return;
    case UnitResult::kNotParked:
      put(out, size, tr(T_EXPLAIN_NOT_PARKED));
      return;
    case UnitResult::kFailed:
      put(out, size, tr(T_EXPLAIN_FAILED));
      return;
    case UnitResult::kRead:
      break;
  }
  const unsigned codes = unit_codes(result);
  if (!codes) {
    put(out, size, tr(result.cleared ? T_EXPLAIN_CLEARED : T_NO_FAULT_CODES));
  } else if (result.cleared && result.total) {
    put(out, size, tr(T_EXPLAIN_CAME_BACK));  // the clear went through; the faults remain
  } else {
    put_number(out, size,
               tr(result.total ? plural(codes, T_EXPLAIN_CODE, T_EXPLAIN_CODES)
                               : plural(codes, T_EXPLAIN_OBD_CODE, T_EXPLAIN_OBD_CODES)),
               codes);
  }
}

void unit_line(const Unit& unit, const UnitResult& result, char* out, size_t size) {
  char text[64];
  putf(out, size, "%s (%s): ", unit.name, tr(unit.role));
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
        putf(item, sizeof(item), "%s%s %s", row ? ", " : "", code,
             code_state(result.codes[i].status));
        break;
      case kObdRow:
        format_obd(result.obd_codes[i].code, code);
        putf(item, sizeof(item), "%s%s OBD", row ? ", " : "", code);
        break;
      default:  // more than it keeps
        putf(item, sizeof(item), "...");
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

/* "Seen 5 times.": how often the unit saw it (255: or more). */
TextId seen_text(int occurrences) {
  return occurrences >= 255 ? T_SEEN_255 : plural(static_cast<unsigned long>(occurrences), T_SEEN_ONCE, T_SEEN_TIMES);
}

/* Mileage grouping follows the selected UI language. */
void format_km(long km, char* out, size_t size) {
  const char* language = ui_language();
  const char* group =
      !strcmp(language, "fr")                                                           ? " "
      : (!strcmp(language, "de") || !strcmp(language, "it") || !strcmp(language, "es")) ? "."
                                                                                        : ",";
  if (km >= 1000000) {
    putf(out, size, "%ld%s%03ld%s%03ld", km / 1000000, group, km / 1000 % 1000, group, km % 1000);
  } else if (km >= 1000) {
    putf(out, size, "%ld%s%03ld", km / 1000, group, km % 1000);
  } else {
    putf(out, size, "%ld", km);
  }
}

/* The likeliest causes of `entry`, a row each. */
void add_causes(CodePage* out, const ObdEntry* entry) {
  for (const char* cause = entry ? obd_causes(*entry) : ""; *cause;) {
    const size_t length = strcspn(cause, "\n");
    char text[kLineMax], line[kLineMax];
    nbt::ui::utf8_copy(text, length < sizeof(text) ? length + 1 : sizeof(text), cause);
    put(line, sizeof(line), tr(T_LIKELY_CAUSE), text);
    add_line(out, line);
    cause += length + (cause[length] ? 1 : 0);
  }
}

/* What the unit keeps of its code; its OBD code, when it has one with a
 * text, describes it in `out->info`. */
void add_details(CodePage* out, const CodeDetails& details, bool has_title) {
  char line[kLineMax], first[32], last[32];
  if (details.state == CodeDetails::kReading) add_line(out, tr(T_DETAILS_READING));
  if (details.state != CodeDetails::kRead) return;
  if (details.occurrences >= 0) {
    put_number(line, sizeof(line), tr(seen_text(details.occurrences)), details.occurrences);
    add_line(out, line);
  }
  format_km(details.km_first, first, sizeof(first));
  format_km(details.km_last, last, sizeof(last));
  if (details.km_first >= 0 && details.km_last > details.km_first) {
    put(line, sizeof(line), tr(T_SEEN_BETWEEN), first, last);
    add_line(out, line);
  } else if (details.km_first >= 0) {
    put(line, sizeof(line), tr(T_SEEN_AT), first);
    add_line(out, line);
  }
  // Flags: 1 next service, 2 next stop, 4 at once (an engine computer gave 6).
  if (details.fault_class > 0 && (details.fault_class & 4)) {
    add_line(out, tr(T_CLASS_AT_ONCE));
  } else if (details.fault_class > 0 && (details.fault_class & 2)) {
    add_line(out, tr(T_CLASS_NEXT_STOP));
  } else if (details.fault_class > 0 && (details.fault_class & 1)) {
    add_line(out, tr(T_CLASS_NEXT_SERVICE));
  }
  const uint16_t obd = sae_code(details.sae);
  if (obd) {
    char code[6];
    format_obd(obd, code);
    const ObdEntry* entry = obd_lookup(obd);
    if (entry) {
      if (has_title) {
        putf(line, sizeof(line), "%s (OBD %s)", obd_title(*entry), code);
        add_line(out, line);
      } else {
        putf(out->info, sizeof(out->info), "%s (OBD %s)", obd_title(*entry), code);
      }
      add_causes(out, entry);
    } else {
      put(line, sizeof(line), tr(T_OBD_CODE), code);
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
    putf(out->title, sizeof(out->title), "%s - %s", unit.name, code);
    fit(out->state, sizeof(out->state), code_state(status));
    const char* title = title_of(unit, result.codes[i].dtc);
    const char* category = code_category(unit, result.codes[i].dtc);
    if (title) {
      fit(out->info, sizeof(out->info), title);
      if (network_code(result.codes[i].dtc)) {
        add_line(out, tr(T_NETWORK_SIGNAL));
      } else if (category) {
        char line[kLineMax];
        put(line, sizeof(line), tr(T_CODE_TYPE), category);
        add_line(out, line);
      }
    } else if (network_code(result.codes[i].dtc)) {
      put(out->info, sizeof(out->info), tr(T_NETWORK_FAULT_INFO));
      add_line(out, tr(T_NETWORK_FOLLOWS));
      char search[kLineMax];
      put(search, sizeof(search), tr(T_SEARCH_SIGNAL), unit.name, code);
      add_line(out, search);
    } else if (category) {
      put(out->info, sizeof(out->info), tr(T_CODE_TYPE), category);
      char search[kLineMax];
      put(search, sizeof(search), tr(T_SEARCH_MEANING), unit.name, code);
      add_line(out, search);
    } else {
      put(out->info, sizeof(out->info), tr(T_SEARCH_BMW_CODE), unit.name, code);
    }
    if (details && details->unit == static_cast<unsigned>(&unit - kUnits) &&
        details->dtc == result.codes[i].dtc) {
      add_details(out, *details, title != NULL);
    }
    if (status & kTestFailed) {
      add_line(out, tr(T_STATUS_FAILING));
      if (status & kConfirmed) add_line(out, tr(T_STATUS_CONFIRMED));
    } else if (status & kConfirmed) {
      add_line(out, tr(T_STATUS_KEPT));
    }
    if ((status & kPending) && !(status & kConfirmed)) {
      add_line(out, tr(T_STATUS_PENDING));
    }
    if ((status & kFailedThisCycle) && !(status & kTestFailed)) {
      add_line(out, tr(T_STATUS_FAILED_THIS_DRIVE));
    }
    if (status & kWarningLight) add_line(out, tr(T_STATUS_WARNING_LIGHT));
    if ((status & kFailedSinceClear) && !(status & (kTestFailed | kConfirmed))) {
      add_line(out, tr(T_STATUS_FAILED_SINCE_CLEAR));
    }
    if (status & kNotTestedSinceClear) {
      add_line(out, tr(T_STATUS_NOT_TESTED_SINCE_CLEAR));
    }
    if (status & kNotTestedThisCycle) add_line(out, tr(T_STATUS_NOT_TESTED_THIS_DRIVE));
    char raw[48], byte[3];
    hex_byte(status, byte);
    put(raw, sizeof(raw), tr(T_STATUS_BYTE), byte);
    add_line(out, raw);
    return true;
  }
  if (kind != kObdRow) return false;
  const ObdCode& obd = result.obd_codes[i];
  format_obd(obd.code, code);
  putf(out->title, sizeof(out->title), "%s - %s", unit.name, code);
  obd_state(obd.kinds, out->state, sizeof(out->state));
  const ObdEntry* entry = obd_lookup(obd.code);
  if (entry) {
    fit(out->info, sizeof(out->info), obd_title(*entry));
  } else {
    put(out->info, sizeof(out->info), tr(T_SEARCH_MAKER_CODE), code);
  }
  if (obd.kinds & kObdStored) add_line(out, tr(T_OBD_STORED));
  if (obd.kinds & kObdPending) add_line(out, tr(T_OBD_PENDING));
  if (obd.kinds & kObdPermanent) {
    add_line(out, tr(T_OBD_PERMANENT));
  }
  add_causes(out, entry);
  if (entry && entry->mil) add_line(out, tr(T_OBD_MIL));
  return true;
}

bool code_search(const Unit& unit, const UnitResult& result, int row, char* out, size_t size) {
  size_t i = 0;
  char code[7];
  switch (code_row(result, row, &i)) {
    case kCodeRow:
      format_code(result.codes[i].dtc, code);
      putf(out, size, "BMW %s %s", unit.name, code);
      return true;
    case kObdRow:
      format_obd(result.obd_codes[i].code, code);
      putf(out, size, "BMW %s", code);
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
      putf(out, size, "%s %s%s%s", code, code_state(result.codes[i].status), note[0] ? ", " : "",
           note);
      return;
    case kMoreRow:
      put_number(out, size, tr(T_MORE_CODES), static_cast<long>(result.total - result.count));
      return;
    case kObdRow: {
      const ObdCode& obd = result.obd_codes[i];
      const ObdEntry* entry = obd_lookup(obd.code);
      format_obd(obd.code, code);
      obd_state(obd.kinds, note, sizeof(note));
      putf(out, size, "%s %s: %s", code, note, entry ? obd_title(*entry) : tr(T_MAKER_CODE));
      if (!entry || !*obd_causes(*entry)) return;
      char list[256];  // the causes, "; " between them
      size_t n = 0;
      for (const char* c = obd_causes(*entry); *c && n + 3 < sizeof(list); ++c) {
        if (*c == '\n') list[n++] = ';';
        list[n++] = *c == '\n' ? ' ' : *c;
      }
      list[n] = 0;
      put(causes, causes_size, tr(T_LIKELY), list);
      return;
    }
    case kNoRow:
      break;
  }
  out[0] = 0;
}

}  // namespace diagnostics
