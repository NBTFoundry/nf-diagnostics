// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_FAULT_TEXT_HPP
#define NF_DIAGNOSTICS_FAULT_TEXT_HPP
#include <stdint.h>
namespace diagnostics {
// The fault titles. Assets stay compressed on disk; databases live in memory.
// A thread of its own unpacks them (tens of megabytes: seconds on a busy head
// unit), so an application starts them after ready was sent and waits for
// nothing: a code shows without its title until they are there.
// UI thread only.

// Starts reading the catalogues and returns at once. False when the reading
// could not start: no titles then.
bool fault_text_start(const char* assets, const char* language);
// Reads them here and now, for a tool or a test: true when one was read.
bool fault_text_open(const char* assets, const char* language);
// True while the catalogues are read: a title may still come.
bool fault_text_loading();
// Waits for the reading, at most `wait_ms` (0: until it ended); true once it
// ended.
bool fault_text_wait(unsigned wait_ms = 0);
// Asks a reading still going to end at its next step, without waiting.
void fault_text_cancel();
// Frees the catalogues, after waiting at most `wait_ms` (0: until it ended)
// for a reading still going. False when it still reads: the catalogues stay
// its own, and only leaving the process may follow.
bool fault_text_close(unsigned wait_ms = 0);
// NULL when neither catalogue names it, or while they are read. Valid until
// the next lookup.
const char* fault_title(uint8_t address, uint32_t dtc);
// The titles' language once read; "en" before.
const char* fault_language();
}  // namespace diagnostics
#endif
