// SPDX-License-Identifier: MPL-2.0
#include "phone_page.hpp"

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

}  // namespace

PhonePage::PhonePage() : unit_(-1), confirm_(-1) {}

bool PhonePage::init() {
  return page_.init();
}

void PhonePage::show(const UnitResult results[kUnitCount], bool busy) {
  if (!page_.available()) return;
  page_.begin();
  if (unit_ >= 0) {
    unit_view(results[unit_]);
  } else {
    overview(results, busy);
  }
  (void)page_.publish();
}

void PhonePage::overview(const UnitResult results[kUnitCount], bool busy) {
  char line[NBT_COMPANION_TEXT_MAX + 1];
  overall(results, busy, false, line, sizeof(line));
  page_.title("Diagnostics");
  page_.text(line);
  advice(results, line, sizeof(line));
  if (line[0]) page_.text(line);
  page_.button("read", "Read all units");
  for (unsigned i = 0; i < kUnitCount; ++i) {
    unit_line(kUnits[i], results[i], line, sizeof(line));
    page_.text(line);
    if (code_rows(results[i])) {
      char id[8], label[32];
      snprintf(id, sizeof(id), "show%u", i);
      snprintf(label, sizeof(label), "%s codes", kUnits[i].name);
      page_.button(id, label);
    }
  }
}

void PhonePage::unit_view(const UnitResult& result) {
  const Unit& unit = kUnits[unit_];
  char line[NBT_COMPANION_TEXT_MAX + 1], causes[NBT_COMPANION_TEXT_MAX + 1];
  snprintf(line, sizeof(line), "%s - %s", unit.name, unit.role);
  page_.title(line);
  explain(result, line, sizeof(line));
  page_.text(line);
  page_.button("back", "All units");
  unsigned used = 4;  // the widgets so far
  if (confirm_ == unit_) {
    snprintf(line, sizeof(line),
             "Clear every fault code of %s (%s)? Only while the car stands still.", unit.name,
             unit.role);
    page_.text(line);
    page_.button("yes", "Clear them");
    page_.button("no", "Keep them");
    used += 3;
  }
  // Each code a line, an OBD code its likeliest causes too; then a key to the
  // states and Clear, which keep their place.
  const int rows = code_rows(result);
  int row = 0;
  for (; row < rows; ++row) {
    code_text(unit, result, row, line, sizeof(line), causes, sizeof(causes));
    if (used + (causes[0] ? 2 : 1) + 3 > NBT_COMPANION_WIDGETS_MAX) break;
    used += page_.text(line) ? 1 : 0;
    if (causes[0]) used += page_.text(causes) ? 1 : 0;
  }
  if (row < rows) {
    snprintf(line, sizeof(line), "And %d more on the car's screen.", rows - row);
    page_.text(line);
  }
  if (result.total) {
    page_.text(
        "active: failing now. stored: failed before, not now. pending: seen, not confirmed.");
  }
  if (rows && confirm_ < 0) {
    char id[8], label[32];
    snprintf(id, sizeof(id), "clear%d", unit_);
    snprintf(label, sizeof(label), "Clear %s codes", unit.name);
    page_.button(id, label);
  }
}

PhonePage::Action PhonePage::next(unsigned* unit) {
  nbt::app::Companion::Event event;
  while (page_.available() && page_.next(&event)) {
    nbt::app::log_info("phone: %s", event.id);
    if (!strcmp(event.id, "read")) return kReadAll;
    if (unit_of(event.id, "show") >= 0) {
      unit_ = unit_of(event.id, "show");
      confirm_ = -1;
    } else if (!strcmp(event.id, "back")) {
      unit_ = confirm_ = -1;
    } else if (unit_of(event.id, "clear") >= 0) {
      unit_ = confirm_ = unit_of(event.id, "clear");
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
