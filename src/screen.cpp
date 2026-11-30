// SPDX-License-Identifier: MPL-2.0
#include "screen.hpp"

#include <stdlib.h>

namespace diagnostics {

Layout layout(int width, int height) {
  Layout l;
  l.width = width;
  l.height = height;
  l.margin = 32;
  l.header = 56;
  l.info_y = l.header + 8;
  l.list_top = l.header + 42;
  // Nine rows on the panel: the list's Read all and eight units.
  l.row = height * 42 / 480;
  if (l.row < 36) l.row = 36;
  l.visible = (height - l.list_top) / l.row;
  if (l.visible < 1) l.visible = 1;
  return l;
}

Screen::Screen(const UnitResult* results, const CodeDetails* details, int width, int height)
    : results_(results),
      details_(details),
      layout_(layout(width, height)),
      page_(kList),
      focus_(0),
      first_(0),
      unit_(0),
      code_(0),
      code_key_(0),
      down_row_(-1),
      down_x_(0),
      down_y_(0),
      step_y_(0),
      dragged_(false) {}

int Screen::code_rows() const {
  return page_ == kUnit ? diagnostics::code_rows(results_[unit_]) : 0;
}

int Screen::items() const {
  switch (page_) {
    case kList:
      return 1 + kUnitCount;
    case kUnit:
      return 2 + code_rows();
    case kCode: {
      CodePage code;
      return code_page(kUnits[unit_], results_[unit_], code_, details_, &code) && code.lines
                 ? code.lines
                 : 1;
    }
    case kConfirm:
      break;
  }
  return 2;
}

void Screen::settle() {
  // A read or a clear took the code away, or moved it: back to its unit.
  if (page_ == kCode && code_key(results_[unit_], code_) != code_key_) {
    page_ = kUnit;
    focus_ = 0;
  }
  const int count = items();
  if (focus_ >= count) focus_ = count - 1;
  if (focus_ < 0) focus_ = 0;
  if (first_ > focus_) first_ = focus_;
  if (focus_ >= first_ + layout_.visible) first_ = focus_ - layout_.visible + 1;
  if (first_ + layout_.visible > count)
    first_ = count > layout_.visible ? count - layout_.visible : 0;
}

void Screen::show(Page page, int focus) {
  page_ = page;
  focus_ = focus;
  first_ = 0;
  settle();
}

void Screen::turn(int detents) {
  down_row_ = -1;
  focus_ += detents;
  settle();
}

Screen::Request Screen::push(unsigned* unit) {
  down_row_ = -1;
  switch (page_) {
    case kList:
      if (focus_ == 0) return kReadAll;
      unit_ = static_cast<unsigned>(focus_ - 1);
      show(kUnit, 0);
      *unit = unit_;
      // Opening a unit not read yet reads it.
      return results_[unit_].state == UnitResult::kNotRead ? kRead : kNothing;
    case kUnit: {
      *unit = unit_;
      if (focus_ == 0) return kRead;
      if (focus_ == 1) {
        show(kConfirm, 0);  // "No" first
        return kNothing;
      }
      size_t index = 0;
      const CodeRow row = code_row(results_[unit_], focus_ - 2, &index);
      if (row != kCodeRow && row != kObdRow) return kNothing;  // "and 3 more"
      code_ = focus_ - 2;
      code_key_ = code_key(results_[unit_], code_);
      show(kCode, 0);
      // What the unit keeps of its own code goes to the log.
      return row == kCodeRow ? kDetails : kNothing;
    }
    case kCode:
      return kNothing;
    case kConfirm:
      *unit = unit_;
      if (focus_ == 1) {
        show(kUnit, 0);
        return kClear;
      }
      show(kUnit, 1);
      return kNothing;
  }
  return kNothing;
}

Screen::Request Screen::back() {
  down_row_ = -1;
  if (page_ == kList) return kClose;
  if (page_ == kConfirm) {
    show(kUnit, 1);
  } else if (page_ == kCode) {
    show(kUnit, 2 + code_);
  } else {
    show(kList, 1 + static_cast<int>(unit_));
  }
  return kNothing;
}

int Screen::row_at(int x, int y) const {
  const int below = y - layout_.list_top;
  if (x < layout_.margin / 2 || x >= layout_.width - layout_.margin / 2 || below < 0) return -1;
  const int row = first_ + below / layout_.row;
  return below / layout_.row < layout_.visible && row < items() ? row : -1;
}

Screen::Request Screen::touch(const nbt::touch::Event& event, unsigned* unit) {
  if (event.phase == nbt::touch::Down) {
    down_row_ = row_at(event.x, event.y);
    down_x_ = event.x;
    down_y_ = step_y_ = event.y;
    dragged_ = false;
    return kNothing;
  }
  if (event.phase == nbt::touch::Cancel) {
    down_row_ = -1;
    return kNothing;
  }
  const int dx = event.x - down_x_, dy = event.y - down_y_;
  if (!dragged_ && abs(dy) > layout_.row / 2 && abs(dy) >= abs(dx)) dragged_ = true;
  if (dragged_) {  // a drag moves the focus, a row's height per step
    const int steps = (step_y_ - event.y) / layout_.row;
    if (steps) {
      step_y_ -= steps * layout_.row;
      const int row = down_row_;
      turn(steps);
      down_row_ = row;
    }
  }
  if (event.phase != nbt::touch::Up) return kNothing;
  const int row = down_row_;
  down_row_ = -1;
  if (dx > layout_.width / 4 && abs(dy) < dx / 2) return back();  // a swipe to the right
  if (!dragged_ && abs(dx) <= layout_.row / 2 && row >= 0 && row == row_at(event.x, event.y)) {
    focus_ = row;
    settle();
    return push(unit);
  }
  return kNothing;
}

}  // namespace diagnostics
