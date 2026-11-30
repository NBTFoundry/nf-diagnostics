// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_PHONE_PAGE_HPP
#define NF_DIAGNOSTICS_PHONE_PAGE_HPP

#include "nbt/app/companion.hpp"
#include "units.hpp"

namespace diagnostics {

/* The page in the phone app (capability `companion`): each unit's codes and
 * Read all; a unit's own view says what each of its codes means and clears
 * them, asking again before it does. */
class PhonePage {
 public:
  enum Action { kNone, kReadAll, kClear };
  PhonePage();
  bool init();
  bool available() const { return page_.available(); }
  void show(const UnitResult results[kUnitCount], bool busy);
  /* The phone's next request; `*unit` for kClear. */
  Action next(unsigned* unit);

 private:
  void overview(const UnitResult results[kUnitCount], bool busy);
  void unit_view(const UnitResult& result);

  nbt::app::Companion page_;
  int unit_;     // the unit shown on its own, or -1 for every unit
  int confirm_;  // the unit whose clear waits for its second tap, or -1
};

}  // namespace diagnostics

#endif
