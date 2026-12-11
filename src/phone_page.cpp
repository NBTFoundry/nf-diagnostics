// SPDX-License-Identifier: MPL-2.0
#include "phone_page.hpp"

#include "choice.hpp"
#include "i18n.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nbt/app/log.hpp"
#include "nbt/ui/kit_text.hpp"

namespace diagnostics {

namespace {

/* "clear3" -> 3 for `prefix` "clear"; -1 when it is not one. */
int unit_of(const char* id, const char* prefix) {
  const size_t n = strlen(prefix);
  if (strncmp(id, prefix, n) || id[n] < '0' || id[n] >= '0' + kUnitCount || id[n + 1]) return -1;
  return id[n] - '0';
}

/* A code row's key ("k1120308": code_key() in hexadecimal) back, or 0. */
uint32_t key_of(const char* key) {
  if (key[0] != 'k' || !key[1] || strlen(key) > 9) return 0;
  char* end = NULL;
  const unsigned long value = strtoul(key + 1, &end, 16);
  return end && !*end ? static_cast<uint32_t>(value) : 0;
}

}  // namespace

PhonePage::PhonePage() : unit_(-1), confirm_(-1), code_(0), first_(0), choosing_(false) {}

bool PhonePage::init() {
  return page_.init();
}

void PhonePage::show(const UnitResult results[kUnitCount], const CodeDetails& details, bool busy,
                     unsigned chosen) {
  if (!page_.available()) return;
  page_.begin();
  int row = -1;
  if (unit_ >= 0 && code_) {
    // The code shown on its own, wherever a read since put it; gone once cleared.
    const int rows = code_rows(results[unit_]);
    for (int r = 0; r < rows && row < 0; ++r) {
      if (code_key(results[unit_], r) == code_) row = r;
    }
    if (row < 0) code_ = 0;
  }
  if (choosing_) {
    choice_view(chosen);
  } else if (row >= 0) {
    code_view(results[unit_], row, details);
  } else if (unit_ >= 0) {
    unit_view(results[unit_]);
  } else {
    overview(results, busy, chosen);
  }
  (void)page_.publish();
}

void PhonePage::overview(const UnitResult results[kUnitCount], bool busy, unsigned chosen) {
  char line[NBT_COMPANION_TEXT_MAX + 1];
  overall(results, busy, line, sizeof(line));
  page_.title(tr(T_TITLE));
  page_.text(line);
  advice(results, line, sizeof(line));
  if (line[0]) page_.text(line);
  // Read all, or "Read 6 of 8 units" once some are turned off.
  const unsigned on = chosen_count(chosen);
  if (on < kUnitCount) {
    put_numbers(line, sizeof(line), tr(T_READ_CHOSEN), on, kUnitCount);
    page_.button("read", line);
  } else {
    page_.button("read", tr(T_READ_ALL));
  }
  // A row a unit: tapped, its codes.
  for (unsigned i = 0; i < kUnitCount; ++i) {
    snprintf(keys_[i], sizeof(keys_[i]), "u%u", i);
    unit_line(kUnits[i], results[i], texts_[i], sizeof(texts_[i]));
    rows_[i].key = keys_[i];
    rows_[i].text = texts_[i];
  }
  page_.list("units", tr(T_PHONE_UNITS), kUnitCount, 0, rows_, kUnitCount);
  page_.button("choose", tr(T_UNITS_TO_READ));
}

void PhonePage::choice_view(unsigned chosen) {
  page_.title(tr(T_UNITS_TO_READ));
  page_.text(tr(T_UNITS_TO_READ_INFO));
  // A row a unit, on or off: tapped, turned the other way.
  for (unsigned i = 0; i < kUnitCount; ++i) {
    const bool on = (chosen >> i) & 1u;
    snprintf(keys_[i], sizeof(keys_[i]), "u%u", i);
    putf(texts_[i], sizeof(texts_[i]), "%s (%s): %s", kUnits[i].name, tr(kUnits[i].role),
         nbt::ui::kit::word(on ? nbt::ui::kit::K_ON : nbt::ui::kit::K_OFF));
    rows_[i].key = keys_[i];
    rows_[i].text = texts_[i];
  }
  page_.list("pick", tr(T_PHONE_TURN_UNIT), kUnitCount, 0, rows_, kUnitCount);
  page_.button("back", tr(T_PHONE_ALL_UNITS));
}

void PhonePage::unit_view(const UnitResult& result) {
  const Unit& unit = kUnits[unit_];
  char line[NBT_COMPANION_TEXT_MAX + 1], causes[NBT_COMPANION_TEXT_MAX + 1];
  putf(line, sizeof(line), "%s - %s", unit.name, tr(unit.role));
  page_.title(line);
  explain(result, line, sizeof(line));
  page_.text(line);
  page_.button("back", tr(T_PHONE_ALL_UNITS));
  if (confirm_ == unit_) {
    put(line, sizeof(line), tr(T_CLEAR_QUESTION), unit.name, tr(unit.role));
    page_.text(line);
    page_.button("yes", tr(T_PHONE_CLEAR_THEM));
    page_.button("no", tr(T_PHONE_KEEP_THEM));
  }
  // A row a code, tapped: its own view. The phone pages through a long list.
  const int rows = code_rows(result);
  if (first_ >= static_cast<unsigned>(rows)) first_ = 0;
  if (rows) {
    size_t n = 0;
    for (int r = static_cast<int>(first_); r < rows && n < kRowsMax; ++r, ++n) {
      code_text(unit, result, r, texts_[n], sizeof(texts_[n]), causes, sizeof(causes));
      const uint32_t key = code_key(result, r);
      if (key) {
        snprintf(keys_[n], sizeof(keys_[n]), "k%x", static_cast<unsigned>(key));
      } else {
        snprintf(keys_[n], sizeof(keys_[n]), "more");
      }
      rows_[n].key = keys_[n];
      rows_[n].text = texts_[n];
    }
    page_.list("codes", tr(T_PHONE_CODES), static_cast<unsigned>(rows), first_, rows_, n);
  }
  if (result.total) {
    page_.text(tr(T_PHONE_LEGEND));
  }
  if (rows && confirm_ < 0) {
    char id[8], label[NBT_COMPANION_TEXT_MAX + 1];
    snprintf(id, sizeof(id), "clear%d", unit_);
    put(label, sizeof(label), tr(T_PHONE_CLEAR_UNIT), unit.name);
    page_.button(id, label);
  }
}

void PhonePage::code_view(const UnitResult& result, int row, const CodeDetails& details) {
  const Unit& unit = kUnits[unit_];
  CodePage code;
  if (!code_page(unit, result, row, &details, &code)) return;
  char line[NBT_COMPANION_TEXT_MAX + 1], query[64];
  page_.title(code.title);
  put(line, sizeof(line), tr(T_PHONE_STATE), code.state);
  page_.text(line);
  if (code.info[0]) {
    fit(line, sizeof(line), code.info);
    page_.text(line);
  }
  for (int i = 0; i < code.lines; ++i) page_.text(code.line[i]);
  if (code_search(unit, result, row, query, sizeof(query))) {
    put(line, sizeof(line), tr(T_PHONE_SEARCH), query);
    page_.search(line, query);
  }
  put(line, sizeof(line), tr(T_PHONE_UNIT_CODES), unit.name);
  page_.button("unit", line);
  page_.button("back", tr(T_PHONE_ALL_UNITS));
}

PhonePage::Action PhonePage::next(unsigned* unit, uint32_t* dtc) {
  nbt::app::Companion::Event event;
  while (page_.available() && page_.next(&event)) {
    nbt::app::log_info("phone: %s %s", event.id, event.value);
    unsigned first = 0;
    if (!strcmp(event.id, "read")) return kReadAll;
    if (!strcmp(event.id, "choose")) {
      choosing_ = true;
      unit_ = confirm_ = -1;
      code_ = 0;
    } else if (!strcmp(event.id, "pick") && choosing_ && unit_of(event.value, "u") >= 0) {
      *unit = static_cast<unsigned>(unit_of(event.value, "u"));
      return kToggle;
    } else if (!strcmp(event.id, "units") && unit_of(event.value, "u") >= 0) {
      choosing_ = false;
      unit_ = unit_of(event.value, "u");
      confirm_ = -1;
      code_ = 0;
      first_ = 0;
    } else if (!strcmp(event.id, "codes") && unit_ >= 0) {
      if (nbt::app::Companion::window(event, &first)) {
        first_ = first;
      } else if (key_of(event.value)) {
        code_ = key_of(event.value);
        confirm_ = -1;
        if (code_ >> 24 == 1) {  // a code of the unit's own: what it keeps of it
          *unit = static_cast<unsigned>(unit_);
          *dtc = code_ & 0xFFFFFF;
          return kDetails;
        }
      }
    } else if (!strcmp(event.id, "back")) {
      choosing_ = false;
      unit_ = confirm_ = -1;
      code_ = 0;
    } else if (!strcmp(event.id, "unit")) {
      code_ = 0;
    } else if (unit_of(event.id, "clear") >= 0) {
      unit_ = confirm_ = unit_of(event.id, "clear");
      code_ = 0;
    } else if (!strcmp(event.id, "yes") && confirm_ >= 0) {
      *unit = static_cast<unsigned>(confirm_);
      confirm_ = -1;
      return kClear;
    } else if (!strcmp(event.id, "no")) {
      confirm_ = -1;
    }
  }
  return kNone;
}

}  // namespace diagnostics
