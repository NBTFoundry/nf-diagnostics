// SPDX-License-Identifier: MPL-2.0
#include "phone_page.hpp"
#include "i18n.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nbt/app/log.hpp"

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

/* `text` in at most NBT_COMPANION_TEXT_MAX bytes, "..." when cut. */
void fit(const char* text, char out[NBT_COMPANION_TEXT_MAX + 1]) {
  const size_t n = strlen(text);
  if (n <= NBT_COMPANION_TEXT_MAX) {
    memcpy(out, text, n + 1);
    return;
  }
  size_t keep = NBT_COMPANION_TEXT_MAX - 3;
  while (keep && (static_cast<unsigned char>(text[keep]) & 0xC0) == 0x80) --keep;  // whole UTF-8
  memcpy(out, text, keep);
  memcpy(out + keep, "...", 4);
}

}  // namespace

PhonePage::PhonePage() : unit_(-1), confirm_(-1), code_(0), first_(0) {}

bool PhonePage::init() {
  return page_.init();
}

void PhonePage::show(const UnitResult results[kUnitCount], const CodeDetails& details, bool busy) {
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
  if (row >= 0) {
    code_view(results[unit_], row, details);
  } else if (unit_ >= 0) {
    unit_view(results[unit_]);
  } else {
    overview(results, busy);
  }
  (void)page_.publish();
}

void PhonePage::overview(const UnitResult results[kUnitCount], bool busy) {
  char line[NBT_COMPANION_TEXT_MAX + 1];
  overall(results, busy, false, line, sizeof(line));
  page_.title(tr("Diagnostics"));
  page_.text(line);
  advice(results, line, sizeof(line));
  if (line[0]) page_.text(line);
  page_.button("read", tr("Read all units"));
  // A row a unit: tapped, its codes.
  for (unsigned i = 0; i < kUnitCount; ++i) {
    format_text(keys_[i], sizeof(keys_[i]), "u%u", i);
    unit_line(kUnits[i], results[i], texts_[i], sizeof(texts_[i]));
    rows_[i].key = keys_[i];
    rows_[i].text = texts_[i];
  }
  page_.list("units", tr("Tap a unit for its codes"), kUnitCount, 0, rows_, kUnitCount);
}

void PhonePage::unit_view(const UnitResult& result) {
  const Unit& unit = kUnits[unit_];
  char line[NBT_COMPANION_TEXT_MAX + 1], causes[NBT_COMPANION_TEXT_MAX + 1];
  format_text(line, sizeof(line), "%s - %s", unit.name, tr(unit.role));
  page_.title(line);
  explain(result, line, sizeof(line));
  page_.text(line);
  page_.button("back", tr("All units"));
  if (confirm_ == unit_) {
    format_text(line, sizeof(line),
                tr("Clear every fault code of %s (%s)? Only while the car stands still."),
                unit.name, tr(unit.role));
    page_.text(line);
    page_.button("yes", tr("Clear them"));
    page_.button("no", tr("Keep them"));
  }
  // A row a code, tapped: its own view. The phone pages through a long list.
  const int rows = code_rows(result);
  if (first_ >= static_cast<unsigned>(rows)) first_ = 0;
  if (rows) {
    size_t n = 0;
    for (int r = static_cast<int>(first_); r < rows && n < kRowsMax; ++r, ++n) {
      code_text(unit, result, r, texts_[n], sizeof(texts_[n]), causes, sizeof(causes));
      const uint32_t key = code_key(result, r);
      format_text(keys_[n], sizeof(keys_[n]), key ? "k%x" : "more", static_cast<unsigned>(key));
      rows_[n].key = keys_[n];
      rows_[n].text = texts_[n];
    }
    page_.list("codes", tr("Tap a code for what it means"), static_cast<unsigned>(rows), first_,
               rows_, n);
  }
  if (result.total) {
    page_.text(
        tr("active: failing now. stored: failed before, not now. pending: seen, not confirmed."));
  }
  if (rows && confirm_ < 0) {
    char id[8], label[32];
    format_text(id, sizeof(id), "clear%d", unit_);
    format_text(label, sizeof(label), tr("Clear %s codes"), unit.name);
    page_.button(id, label);
  }
}

void PhonePage::code_view(const UnitResult& result, int row, const CodeDetails& details) {
  const Unit& unit = kUnits[unit_];
  CodePage code;
  if (!code_page(unit, result, row, &details, &code)) return;
  char line[NBT_COMPANION_TEXT_MAX + 1], query[64];
  page_.title(code.title);
  format_text(line, sizeof(line), tr("State: %s."), code.state);
  page_.text(line);
  if (code.info[0]) {
    fit(code.info, line);
    page_.text(line);
  }
  for (int i = 0; i < code.lines; ++i) page_.text(code.line[i]);
  if (code_search(unit, result, row, query, sizeof(query))) {
    format_text(line, sizeof(line), tr("Search Google: %s"), query);
    page_.search(line, query);
  }
  format_text(line, sizeof(line), tr("All %s codes"), unit.name);
  page_.button("unit", line);
  page_.button("back", tr("All units"));
}

PhonePage::Action PhonePage::next(unsigned* unit, uint32_t* dtc) {
  nbt::app::Companion::Event event;
  while (page_.available() && page_.next(&event)) {
    nbt::app::log_info("phone: %s %s", event.id, event.value);
    unsigned first = 0;
    if (!strcmp(event.id, "read")) return kReadAll;
    if (!strcmp(event.id, "units") && unit_of(event.value, "u") >= 0) {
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
