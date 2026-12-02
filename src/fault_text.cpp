// SPDX-License-Identifier: MPL-2.0
#include "fault_text.hpp"

#include <stddef.h>

namespace diagnostics {
namespace {

/* The first entry whose key is not below `key`. */
unsigned lower_bound(uint32_t key) {
  unsigned low = 0, high = kFaultEntryCount;
  while (low < high) {
    const unsigned middle = low + (high - low) / 2;
    if (kFaultEntries[middle].key < key) {
      low = middle + 1;
    } else {
      high = middle;
    }
  }
  return low;
}

}  // namespace

const char* fault_title(uint8_t address, uint32_t dtc) {
  const uint32_t key = static_cast<uint32_t>(address) << 24 | (dtc & 0xFFFFFFu);
  const unsigned at = lower_bound(key);
  if (at >= kFaultEntryCount || kFaultEntries[at].key != key) return NULL;
  return kFaultText + kFaultEntries[at].title;
}

}  // namespace diagnostics
