// SPDX-License-Identifier: MPL-2.0
#include "i18n.hpp"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
namespace diagnostics {
extern const char* const kUiMessages[][7];
extern const unsigned kUiMessageCount;
namespace {
unsigned current_language = 0;
const char* const codes[] = {"en", "fr", "de", "it", "es", "zh", "ja"};
}  // namespace
void set_language(const char* code) {
  current_language = 0;
  for (unsigned i = 0; code && i < 7; ++i) {
    if (!strcmp(code, codes[i])) current_language = i;
  }
}
const char* ui_language() {
  return codes[current_language];
}
const char* tr(const char* english) {
  unsigned low = 0, high = kUiMessageCount;
  while (low < high) {
    const unsigned at = low + (high - low) / 2;
    if (strcmp(kUiMessages[at][0], english) < 0)
      low = at + 1;
    else
      high = at;
  }
  return low < kUiMessageCount && !strcmp(kUiMessages[low][0], english)
             ? kUiMessages[low][current_language]
             : english;
}
const char* trn(const char* one, const char* many, unsigned count) {
  return tr(count == 1 ? one : many);
}
void format_text(char* out, size_t size, const char* format, ...) {
  if (!size) return;
  va_list args;
  va_start(args, format);
  const int length = vsnprintf(out, size, tr(format), args);
  va_end(args);
  if (length < 0) {
    out[0] = 0;
    return;
  }
  if (static_cast<size_t>(length) < size) return;
  if (size > 4) {
    size_t at = size - 4;
    while (at && (static_cast<unsigned char>(out[at]) & 0xC0) == 0x80) --at;
    memcpy(out + at, "...", 4);
  } else {
    // These tiny buffers hold protocol identifiers; still avoid partial UTF-8.
    size_t keep = size - 1, start = keep;
    while (start && (static_cast<unsigned char>(out[start - 1]) & 0xC0) == 0x80) --start;
    if (start) {
      const unsigned char lead = static_cast<unsigned char>(out[start - 1]);
      const size_t need = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
      if (keep - (start - 1) < need) keep = start - 1;
    }
    out[keep] = 0;
  }
}
}  // namespace diagnostics
