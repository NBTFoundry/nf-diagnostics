// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_PHONE_PAGE_HPP
#define NF_DIAGNOSTICS_PHONE_PAGE_HPP

#include <stdint.h>

#include "nbt/app/companion.hpp"
#include "units.hpp"

namespace diagnostics {

/* The page in the phone app (capability `companion`): the units as a list
 * and Read all; a tapped unit lists its codes and clears them, asking again
 * before it does; a tapped code has its own view, with what the unit keeps of
 * it and a web search for it; Units to read lists the units, a tap turning
 * one on or off for Read all. */
class PhonePage {
 public:
  enum Action { kNone, kReadAll, kClear, kDetails, kToggle };
  PhonePage();
  bool init();
  bool available() const { return page_.available(); }
  /* `chosen`: the units Read all reads (choice.hpp). */
  void show(const UnitResult results[kUnitCount], const CodeDetails& details, bool busy,
            unsigned chosen);
  /* The phone's next request; `*unit` for kClear, kDetails and kToggle (turn
   * it on or off for Read all), `*dtc` for kDetails (what the unit keeps of
   * that code). */
  Action next(unsigned* unit, uint32_t* dtc);

 private:
  enum { kRowsMax = NBT_COMPANION_ROWS_MAX, kKeyMax = 12 };
  void overview(const UnitResult results[kUnitCount], bool busy, unsigned chosen);
  void choice_view(unsigned chosen);
  void unit_view(const UnitResult& result);
  void code_view(const UnitResult& result, int row, const CodeDetails& details);

  nbt::app::Companion page_;
  int unit_;        // the unit shown on its own, or -1 for every unit
  int confirm_;     // the unit whose clear waits for its second tap, or -1
  uint32_t code_;   // code_key() of the code shown on its own, or 0
  unsigned first_;  // the first row of the unit's code list the phone shows
  bool choosing_;   // Units to read shown
  char keys_[kRowsMax][kKeyMax];
  char texts_[kRowsMax][NBT_COMPANION_TEXT_MAX + 1];
  nbt::app::Companion::Row rows_[kRowsMax];
};

}  // namespace diagnostics

#endif
