// SPDX-License-Identifier: MPL-2.0
/* ui_probe <language> <count> <size>: "Seen <count> times." in `language`
 * filled into `size` bytes, then a mixed text cut to it (tests/test_ui_text.py). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "i18n.hpp"

int main(int argc, char** argv) {
  if (argc != 4) return 2;
  nbt::ui::set_language(nbt::ui::language_from_code(argv[1]));
  const unsigned long count = strtoul(argv[2], NULL, 10);
  const unsigned long size = strtoul(argv[3], NULL, 10);
  char out[256];
  if (!size || size >= sizeof(out)) return 2;
  memset(out, 'Z', sizeof(out));
  const diagnostics::TextId seen =
      count >= 255 ? diagnostics::T_SEEN_255
                   : diagnostics::plural(count, diagnostics::T_SEEN_ONCE, diagnostics::T_SEEN_TIMES);
  diagnostics::put_number(out, size, diagnostics::tr(seen), static_cast<long>(count));
  printf("%s\n%s\n", diagnostics::ui_language(), out);
  if (out[size] != 'Z') return 3;
  diagnostics::putf(out, size, "%s", "é中日…abc");
  puts(out);
  return out[size] != 'Z' ? 3 : 0;
}
