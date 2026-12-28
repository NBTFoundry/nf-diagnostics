// SPDX-License-Identifier: MPL-2.0
#include "screen.hpp"

#include <string.h>

#include "choice.hpp"
#include "fault_text.hpp"
#include "i18n.hpp"
#include "nbt/app/log.hpp"
#include "nbt/ui/kit_text.hpp"

namespace diagnostics {

namespace {

using nbt::ui::Action;

/* Where a row's detail starts (the kit's density 1 pixels): right of a unit's
 * name or a code. */
const int32_t kDetailX = 96;

}  // namespace

Screen::Screen(const UnitResult* results, const CodeDetails* details, const unsigned* chosen)
    : results_(results),
      details_(details),
      chosen_(chosen),
      page_(kList),
      unit_(0),
      code_(0),
      code_key_(0),
      asking_(false),
      available_(true),
      version_(0),
      made_page_(-1),
      made_unit_(-1),
      made_code_(-1),
      made_chosen_(0),
      made_loading_(false) {
  focus_[kList] = focus_[kUnit] = focus_[kCode] = focus_[kChoice] = 0;
  code_page_.lines = 0;
  title_[0] = status_[0] = line_[0][0] = line_[1][0] = 0;
}

void Screen::show(PageId page, size_t focus) {
  page_ = page;
  focus_[page] = focus;
}

void Screen::open_unit(unsigned unit) {
  unit_ = unit < kUnitCount ? unit : 0;
  asking_ = false;
  show(kUnit, 0);
}

void Screen::open_choice() {
  asking_ = false;
  show(kChoice, 0);
}

void Screen::ask() {
  asking_ = true;
  question_ = nbt::ui::Dialog();  // "No" first: the answer that changes nothing
}

void Screen::settle() {
  // A read or a clear took the code away, or moved it: back to its unit.
  if (page_ == kCode && code_key(results_[unit_], code_) != code_key_) show(kUnit, 0);
}

void Screen::rows(uint64_t version) {
  const unsigned chosen = *chosen_;
  const bool loading = fault_text_loading();
  if (version == version_ && made_page_ == page_ && made_unit_ == static_cast<int>(unit_) &&
      made_code_ == code_ && made_chosen_ == chosen && made_loading_ == loading) {
    return;
  }
  made_loading_ = loading;
  version_ = version;
  made_page_ = page_;
  made_unit_ = static_cast<int>(unit_);
  made_code_ = code_;
  made_chosen_ = chosen;
  items_.clear();
  char text[512], value[64];
  if (page_ == kList) {
    // Read all, or "Read 6 of 8 units" once some are turned off.
    const unsigned on = chosen_count(chosen);
    if (on < kUnitCount) {
      put_numbers(text, sizeof(text), tr(T_READ_CHOSEN), on, kUnitCount);
      items_.add(text, nbt::ui::kItemAction);
    } else {
      items_.add(tr(T_READ_ALL), nbt::ui::kItemAction);
    }
    for (unsigned i = 0; i < kUnitCount; ++i) {
      summary(results_[i], value, sizeof(value));
      const bool codes = results_[i].state == UnitResult::kRead && results_[i].total;
      items_.add(kUnits[i].name, nbt::ui::kItemEntry, value, codes ? nbt::ui::kItemWarn : 0);
      items_.set_detail(items_.count() - 1, tr(kUnits[i].role));
    }
    items_.add(tr(T_UNITS_TO_READ));
    return;
  }
  if (page_ == kChoice) {
    for (unsigned i = 0; i < kUnitCount; ++i) {
      const bool on = (chosen >> i) & 1u;
      items_.add(kUnits[i].name, nbt::ui::kItemEntry,
                 nbt::ui::kit::word(on ? nbt::ui::kit::K_ON : nbt::ui::kit::K_OFF));
      items_.set_detail(items_.count() - 1, tr(kUnits[i].role));
    }
    return;
  }
  if (page_ == kCode) {
    if (!code_page(kUnits[unit_], results_[unit_], code_, details_, &code_page_)) {
      code_page_.lines = 0;
      code_page_.title[0] = code_page_.state[0] = code_page_.info[0] = 0;
    }
    for (int i = 0; i < code_page_.lines; ++i) {
      items_.add(code_page_.line[i], nbt::ui::kItemEntry, NULL, nbt::ui::kItemSmall);
    }
    return;
  }
  const UnitResult& result = results_[unit_];
  items_.add(tr(T_READ_AGAIN), nbt::ui::kItemAction);
  items_.add(tr(T_CLEAR_CODES), nbt::ui::kItemAction);
  const int codes = code_rows(result);
  for (int row = 0; row < codes; ++row) {
    size_t at = 0;
    char code[7];
    switch (code_row(result, row, &at)) {
      case kCodeRow: {
        const Code& c = result.codes[at];
        format_code(c.dtc, code);
        code_note(kUnits[unit_], c, text, sizeof(text));
        items_.add(code, nbt::ui::kItemEntry, code_state(c.status),
                   (c.status & 0x01) ? nbt::ui::kItemWarn : 0);  // failing now
        items_.set_detail(items_.count() - 1, text);
        break;
      }
      case kMoreRow:
        put_number(text, sizeof(text), tr(T_MORE_CODES),
                   static_cast<long>(result.total - result.count));
        items_.add(text);
        break;
      case kObdRow: {
        const ObdCode& obd = result.obd_codes[at];
        const ObdEntry* entry = obd_lookup(obd.code);
        char kinds[48];
        format_obd(obd.code, code);
        obd_kinds(obd.kinds, kinds, sizeof(kinds));
        putf(value, sizeof(value), "OBD %s", kinds);
        items_.add(code, nbt::ui::kItemEntry, value,
                   (obd.kinds & (kObdStored | kObdPermanent)) ? nbt::ui::kItemWarn : 0);
        items_.set_detail(items_.count() - 1, entry ? obd_title(*entry) : tr(T_MAKER_CODE_ROW));
        break;
      }
      case kNoRow:
        break;
    }
  }
}

void Screen::fill(nbt::ui::Page& page, uint64_t version, bool available, bool busy) {
  page = nbt::ui::Page();
  available_ = available;
  if (!available) {  // the screen only says so; BACK or Close leaves
    page.title = tr(T_TITLE);
    question_.title = tr(T_TITLE);
    question_.text = tr(T_NO_DIAG);
    question_.lines = 3;
    question_.items[0] = nbt::ui::kit::word(nbt::ui::kit::K_CLOSE);
    question_.item_count = 1;
    page.dialog = &question_;
    return;
  }
  rows(version);
  page.items = &items_;
  page.detail_x = kDetailX;
  if (page_ == kList) {
    page.title = tr(T_TITLE);
    page.busy = busy;
    overall(results_, busy, line_[0], sizeof(line_[0]));
    page.add_line(line_[0]);
    advice(results_, line_[1], sizeof(line_[1]));
    if (line_[1][0] && !busy) page.add_line(line_[1]);
  } else if (page_ == kChoice) {
    page.title = tr(T_UNITS_TO_READ);
    page.add_line(tr(T_UNITS_TO_READ_INFO));
  } else if (page_ == kUnit) {
    const Unit& u = kUnits[unit_];
    putf(title_, sizeof(title_), "%s - %s", u.name, tr(u.role));
    page.title = title_;
    summary(results_[unit_], status_, sizeof(status_));
    page.status = status_;
    explain(results_[unit_], line_[0], sizeof(line_[0]));
    page.add_line(line_[0]);
  } else {
    page.title = code_page_.title;
    page.status = code_page_.state;
    if (code_page_.info[0]) page.add_line(code_page_.info);
  }
  const size_t count = items_.count();
  if (count && focus_[page_] >= count) focus_[page_] = count - 1;
  page.focus = focus_[page_];
  if (asking_ && page_ == kUnit) {
    const Unit& u = kUnits[unit_];
    put(line_[1], sizeof(line_[1]), tr(T_CLEAR_QUESTION), u.name, tr(u.role));
    question_.title = tr(T_CLEAR_TITLE);
    question_.text = line_[1];
    question_.lines = 3;
    question_.items[0] = nbt::ui::kit::word(nbt::ui::kit::K_NO);
    question_.items[1] = tr(T_CLEAR_YES);
    question_.item_count = 2;
    page.dialog = &question_;
  }
}

Screen::Request Screen::act(const nbt::ui::Page& page, const Action& action, unsigned* unit) {
  if (!available_) {
    const bool leave = action.kind == Action::kAnswer || action.kind == Action::kDismiss ||
                       action.kind == Action::kBack || action.kind == Action::kQuit;
    return leave ? kClose : kNothing;
  }
  if (page.items == &items_) focus_[page_] = page.focus;
  *unit = unit_;
  switch (action.kind) {
    case Action::kQuit:
      return kClose;
    case Action::kAnswer:
      if (!asking_) return kNothing;
      asking_ = false;
      if (action.index == 1) {  // Yes, clear them
        show(kUnit, 0);
        return kClear;
      }
      nbt::app::log_info("%s: clear: kept", kUnits[unit_].name);
      show(kUnit, 1);
      return kNothing;
    case Action::kDismiss:
      if (asking_) {
        nbt::app::log_info("%s: clear: kept", kUnits[unit_].name);
        show(kUnit, 1);
      }
      asking_ = false;
      return kNothing;
    case Action::kBack:
      if (page_ == kList) return kClose;
      if (page_ == kCode) {
        show(kUnit, static_cast<size_t>(2 + code_));
      } else if (page_ == kChoice) {
        show(kList, 1 + kUnitCount);  // on Units to read
      } else {
        show(kList, 1 + unit_);
      }
      return kNothing;
    case Action::kChoose:
      break;
    default:
      return kNothing;
  }
  const size_t index = action.index;
  switch (page_) {
    case kList:
      if (index == 0) return kReadAll;
      if (index > kUnitCount) {  // Units to read
        open_choice();
        return kNothing;
      }
      unit_ = static_cast<unsigned>(index - 1);
      *unit = unit_;
      show(kUnit, 0);
      // Opening a unit not read yet reads it.
      return results_[unit_].state == UnitResult::kNotRead ? kRead : kNothing;
    case kUnit: {
      if (index == 0) return kRead;
      if (index == 1) {
        nbt::app::log_info("%s: clear: asked", kUnits[unit_].name);
        ask();
        return kNothing;
      }
      size_t at = 0;
      const int row = static_cast<int>(index) - 2;
      const CodeRow kind = code_row(results_[unit_], row, &at);
      if (kind != kCodeRow && kind != kObdRow) return kNothing;  // "and 3 more"
      code_ = row;
      code_key_ = code_key(results_[unit_], code_);
      show(kCode, 0);
      // What the unit keeps of its own code: asked, and logged.
      return kind == kCodeRow ? kDetails : kNothing;
    }
    case kChoice:
      if (index >= kUnitCount) return kNothing;
      *unit = static_cast<unsigned>(index);
      return kToggle;
    case kCode:
      break;
  }
  return kNothing;
}

}  // namespace diagnostics
