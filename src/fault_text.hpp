// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_FAULT_TEXT_HPP
#define NF_DIAGNOSTICS_FAULT_TEXT_HPP
#include <stdint.h>
namespace diagnostics {
// UI thread only. Assets stay compressed on disk; databases live in memory.
bool fault_text_open(const char* assets, const char* language);
void fault_text_close();
// NULL when neither catalogue names it. Valid until the next lookup.
const char* fault_title(uint8_t address, uint32_t dtc);
const char* fault_language();
}  // namespace diagnostics
#endif
