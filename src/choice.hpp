// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_CHOICE_HPP
#define NF_DIAGNOSTICS_CHOICE_HPP

#include <stddef.h>

#include "units.hpp"

namespace diagnostics {

/* The units Read all reads, the driver's choice ("Units to read", on the
 * screen and the phone): a bit each, bit i for kUnits[i]. Every unit until
 * the driver turns one off; one always stays on. A unit turned off is still
 * read when opened on its own. */
enum { kAllUnits = (1u << kUnitCount) - 1 };

/* How many units `chosen` turns on. */
unsigned chosen_count(unsigned chosen);
/* `chosen` with `unit` turned on or off; the last unit on stays on. */
unsigned toggle_unit(unsigned chosen, unsigned unit);

/* The choice as the application keeps it in its own folder (NBT_DATA_DIR),
 * the file `units`: "NBTUNITS1\n" then "off=<address>,...\n", the addresses
 * (hexadecimal) of the units turned off. Addresses, not rows: an address
 * this version does not read is ignored, and a unit a later version adds
 * starts on. Other lines are ignored. */
/* `text` into `*chosen`; false (and every unit) when it is not that file. */
bool parse_choice(const char* text, size_t size, unsigned* chosen);
/* The file for `chosen`; its length, or 0 when it does not fit `size`. */
size_t format_choice(unsigned chosen, char* out, size_t size);
/* <dir>/units; every unit without one, or when it is not that file. */
unsigned load_choice(const char* dir);
/* <dir>/units written whole (a new file renamed over the old one, mode
 * 0600); false when it could not be, the old one then kept. */
bool save_choice(const char* dir, unsigned chosen);

}  // namespace diagnostics

#endif
