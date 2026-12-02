// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_FAULT_TEXT_HPP
#define NF_DIAGNOSTICS_FAULT_TEXT_HPP

#include <stdint.h>

namespace diagnostics {

/* One fault code's title in the catalogue (src/generated/fault_text.cpp):
 * `key` is the diagnostic address in its top byte and the code in the three
 * below it, `title` an offset into kFaultText. Sorted by key; a code whose
 * ECU variants disagree carries several entries, most common first. */
struct FaultEntry {
  uint32_t key;
  uint32_t title;
};
extern const char kFaultText[];
extern const FaultEntry kFaultEntries[];
extern const unsigned kFaultEntryCount;

/* The title of `dtc` in the unit at `address`, e.g. "DME: VANOS intake", or
 * NULL when the catalogue has none. */
const char* fault_title(uint8_t address, uint32_t dtc);

}  // namespace diagnostics

#endif
