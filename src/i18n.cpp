// SPDX-License-Identifier: MPL-2.0
#include "i18n.hpp"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace diagnostics {

namespace {

const size_t kFullMax = 1024;  // a text before it is cut to its buffer

}  // namespace

const char* ui_language() {
  return nbt::ui::language_code(nbt::ui::language());
}

TextId plural(unsigned long count, TextId one, TextId many) {
  return count == 1 ? one : many;
}

void fit(char* out, size_t size, const char* text) {
  if (!size) return;
  const size_t n = strlen(text);
  if (n < size) {
    memcpy(out, text, n + 1);
    return;
  }
  if (size <= 4) {  // no room for dots: a whole character less
    nbt::ui::utf8_copy(out, size, text);
    return;
  }
  size_t keep = size - 4;
  while (keep && (static_cast<unsigned char>(text[keep]) & 0xC0) == 0x80) --keep;
  memcpy(out, text, keep);
  memcpy(out + keep, "...", 4);
}

void put(char* out, size_t size, const char* text, const char* a, const char* b) {
  char full[kFullMax];
  nbt::ui::textf(full, sizeof(full), text, a, b);
  fit(out, size, full);
}

void put_number(char* out, size_t size, const char* text, long a) {
  char number[24];
  snprintf(number, sizeof(number), "%ld", a);
  put(out, size, text, number);
}

void put_numbers(char* out, size_t size, const char* text, long a, long b) {
  char first[24], second[24];
  snprintf(first, sizeof(first), "%ld", a);
  snprintf(second, sizeof(second), "%ld", b);
  put(out, size, text, first, second);
}

void putf(char* out, size_t size, const char* format, ...) {
  char full[kFullMax];
  va_list args;
  va_start(args, format);
  const int n = vsnprintf(full, sizeof(full), format, args);
  va_end(args);
  if (n < 0) full[0] = 0;
  fit(out, size, full);
}

}  // namespace diagnostics
