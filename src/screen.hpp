// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_SCREEN_HPP
#define NF_DIAGNOSTICS_SCREEN_HPP

#include <stdint.h>

#include "nbt/touch/input.hpp"
#include "units.hpp"

namespace diagnostics {

/* Where things are on a panel of `width` x `height`: the header strip, one
 * line of text under it, then the rows. The view draws by it and the touch
 * screen is read by it. */
struct Layout {
  int width, height;
  int margin;    // left and right of the text
  int header;    // the header strip's height
  int info_y;    // the line under it
  int list_top;  // the first row
  int row;       // a row's height, its gap included
  int visible;   // rows that fit
};
Layout layout(int width, int height);

/* The iDrive screen's state: the list (Read all, then each unit), a unit
 * (Read again, Clear codes, then its codes), a code (what it means) and the
 * question before a clear. The knob moves, a push chooses, BACK goes up a
 * page and leaves from the list. */
class Screen {
 public:
  enum Page { kList, kUnit, kConfirm, kCode };
  enum Request { kNothing, kReadAll, kRead, kClear, kClose, kDetails };

  /* `results`: kUnitCount of them, and the last code's `details`, kept up to
   * date by the caller. */
  Screen(const UnitResult* results, const CodeDetails* details, int width, int height);

  void turn(int detents);
  /* What a push asks for; `*unit` for kRead, kClear and kDetails (then
   * code() is the code's row). */
  Request push(unsigned* unit);
  /* BACK: up a page; kClose on the list. */
  Request back();
  Request touch(const nbt::touch::Event& event, unsigned* unit);
  /* After the results changed: the focus stays on a row that exists. */
  void settle();

  Page page() const { return page_; }
  unsigned unit() const { return unit_; }
  int focus() const { return focus_; }
  /* The first row shown: the list scrolls to keep the focus in sight. */
  int first() const { return first_; }
  int items() const;
  /* On a unit's page: its code rows (units.hpp, code_rows). */
  int code_rows() const;
  /* On a code's page: its row among the unit's codes. */
  int code() const { return code_; }
  const Layout& where() const { return layout_; }
  const CodeDetails* details() const { return details_; }

 private:
  void show(Page page, int focus);
  int row_at(int x, int y) const;

  const UnitResult* results_;
  const CodeDetails* details_;
  Layout layout_;
  Page page_;
  int focus_, first_;
  unsigned unit_;
  int code_;
  uint32_t code_key_;  // what code_ showed: a read that moves it closes the page
  int down_row_, down_x_, down_y_, step_y_;
  bool dragged_;
};

}  // namespace diagnostics

#endif
