// SPDX-License-Identifier: MPL-2.0
#include "obd.hpp"
#include "i18n.hpp"

#include <stdio.h>
#include <string.h>

namespace diagnostics {

bool parse_obd(uint8_t service, const uint8_t* answer, size_t size, uint8_t kind, ObdCode* codes,
               size_t* count, size_t max) {
  if (!answer || size < 1 || answer[0] != static_cast<uint8_t>(service + 0x40)) return false;
  // On CAN (ISO 15765-4) a count comes first, so the size is even; older links
  // give the pairs alone.
  size_t at = 1, end = size;
  if (size % 2 == 0) {
    at = 2;
    if (end > at + 2u * answer[1]) end = at + 2u * answer[1];
  }
  for (; at + 2 <= end; at += 2) {
    const uint16_t code = static_cast<uint16_t>(answer[at] << 8 | answer[at + 1]);
    if (!code) continue;  // padding
    size_t i = 0;
    while (i < *count && codes[i].code != code) ++i;
    if (i == *count) {
      if (*count >= max) continue;
      codes[i].code = code;
      codes[i].kinds = 0;
      ++*count;
    }
    codes[i].kinds |= kind;
  }
  return true;
}

void format_obd(uint16_t code, char out[6]) {
  format_text(out, 6, "%c%04X", "PCBU"[code >> 14], static_cast<unsigned>(code & 0x3FFF));
}

uint8_t obd_service(ObdKind kind) {
  return kind == kObdStored ? 0x03 : kind == kObdPending ? 0x07 : 0x0A;
}

void obd_kinds(uint8_t kinds, char* out, size_t size) {
  format_text(out, size, "%s%s%s%s%s", kinds & kObdStored ? tr("stored") : "",
              kinds & kObdStored && kinds & (kObdPending | kObdPermanent) ? ", " : "",
              kinds & kObdPending ? tr("pending") : "",
              kinds & kObdPending && kinds & kObdPermanent ? ", " : "",
              kinds & kObdPermanent ? tr("permanent") : "");
}

const ObdEntry* obd_lookup(uint16_t code) {
  unsigned low = 0, high = kObdEntryCount;
  while (low < high) {
    const unsigned mid = (low + high) / 2;
    if (kObdEntries[mid].code < code) {
      low = mid + 1;
    } else {
      high = mid;
    }
  }
  return low < kObdEntryCount && kObdEntries[low].code == code ? &kObdEntries[low] : NULL;
}

}  // namespace diagnostics
