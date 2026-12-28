// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_SCREEN_HPP
#define NF_DIAGNOSTICS_SCREEN_HPP

#include <stdint.h>

#include "nbt/ui/nav.hpp"
#include "nbt/ui/page.hpp"
#include "units.hpp"

namespace diagnostics {

/* The car's screen, in NBT Manager's look with the SDK's UI kit (nbt/ui/,
 * sdk/docs/ui.md): the list (Read all, each unit, then Units to read), a
 * unit (Read again, Clear codes, then its codes), a code (what it means), the
 * question before a clear over the unit, and the units Read all reads, each
 * turned on or off. fill() builds the page from the state and
 * the results every frame; act() changes the state from what the driver did
 * (the controller, the touch screen, a gamepad, the desktop's keys). */
class Screen {
 public:
  enum PageId { kList, kUnit, kCode, kChoice };
  enum Request { kNothing, kReadAll, kRead, kClear, kClose, kDetails, kToggle };
  // The rows a unit's page can have: Read again, Clear codes, its codes,
  // "and 3 more", its OBD codes; a code's page its lines.
  enum { kRowsMax = 2 + kCodesMax + 1 + kObdMax };

  /* `results`: kUnitCount of them, the last code's `details` and the units
   * Read all reads (`chosen`, choice.hpp), kept up to date by the caller. */
  Screen(const UnitResult* results, const CodeDetails* details, const unsigned* chosen);

  /* After the results changed: a code page whose code a read took away or
   * moved closes. */
  void settle();
  /* `page` as the state shows it: the results at `version` (they change
   * only with it), `available` diagnostics, `busy` reading or clearing. The
   * rows are made again when the fault titles have been read too. */
  void fill(nbt::ui::Page& page, uint64_t version, bool available, bool busy);
  /* What `action` on `page` (as filled) asks for; `*unit` for kRead, kClear,
   * kDetails (then code() is the code's row) and kToggle (turn it on or off
   * for Read all). */
  Request act(const nbt::ui::Page& page, const nbt::ui::Action& action, unsigned* unit);

  PageId page() const { return page_; }
  unsigned unit() const { return unit_; }
  /* On a code's page: its row among the unit's codes. */
  int code() const { return code_; }
  bool asking() const { return asking_; }

  /* For a health check, which draws each page once: a unit's page, the
   * question over it. */
  void open_unit(unsigned unit);
  void ask();
  void open_choice();

 private:
  Screen(const Screen&);
  Screen& operator=(const Screen&);

  void show(PageId page, size_t focus);
  void rows(uint64_t version);

  const UnitResult* results_;
  const CodeDetails* details_;
  const unsigned* chosen_;
  PageId page_;
  unsigned unit_;
  int code_;
  uint32_t code_key_;  // what code_ showed: a read that moves it closes the page
  bool asking_, available_;
  size_t focus_[4];
  // The rows, made again when what they show changed.
  nbt::ui::ItemList<kRowsMax> items_;
  uint64_t version_;
  int made_page_, made_unit_, made_code_;
  unsigned made_chosen_;
  bool made_loading_;  // the fault titles were still read: made again with them
  nbt::ui::Dialog question_;
  CodePage code_page_;
  char title_[128], status_[64], line_[2][512];
};

}  // namespace diagnostics

#endif
