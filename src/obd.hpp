// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_OBD_HPP
#define NF_DIAGNOSTICS_OBD_HPP

#include <stddef.h>
#include <stdint.h>

namespace diagnostics {

/* One generic OBD-II code's text (src/generated/obd_text.cpp, from OBDex,
 * CC0-1.0): `code` as SAE J2012's two bytes (P0301 = 0x0301; C, B and U set
 * the two top bits), offsets into kObdText of its title and of its likeliest
 * causes, one per line. `mil`: the code usually turns the engine light on. */
struct ObdEntry {
  uint16_t code;
  uint8_t mil;
  uint32_t title, causes;
};
extern const char kObdText[];
extern const ObdEntry kObdEntries[];
extern const unsigned kObdEntryCount;

/* How the engine computer reports an OBD code: stored (service 03),
 * pending (07), permanent (0A). */
enum ObdKind { kObdStored = 1, kObdPending = 2, kObdPermanent = 4 };
struct ObdCode {
  uint16_t code;
  uint8_t kinds;
};

/* The codes of an OBD answer (43, 47 or 4A: on CAN a count then two bytes
 * each) merged into `codes` (`*count` of at most `max`) with `kind`; false
 * when it is not a positive answer to `service`. */
bool parse_obd(uint8_t service, const uint8_t* answer, size_t size, uint8_t kind, ObdCode* codes,
               size_t* count, size_t max);
/* "P0301". */
void format_obd(uint16_t code, char out[6]);
/* The service each kind is read with: 03, 07, 0A. */
uint8_t obd_service(ObdKind kind);
/* "stored", "pending", "permanent", "stored, permanent"... */
void obd_kinds(uint8_t kinds, char* out, size_t size);
/* The text of a generic code, or NULL (a code of the car's maker: P1xxx...). */
const ObdEntry* obd_lookup(uint16_t code);
inline const char* obd_title(const ObdEntry& entry) {
  return kObdText + entry.title;
}
/* The likeliest causes, one per line ("" when none is known). */
inline const char* obd_causes(const ObdEntry& entry) {
  return kObdText + entry.causes;
}

}  // namespace diagnostics

#endif
