// SPDX-License-Identifier: MPL-2.0
#include "i18n.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char** argv) {
  if (argc != 4) return 2;
  diagnostics::set_language(argv[1]);
  const unsigned count = static_cast<unsigned>(strtoul(argv[2], NULL, 10));
  const unsigned size = static_cast<unsigned>(strtoul(argv[3], NULL, 10));
  char out[256];
  if (!size || size >= sizeof(out)) return 2;
  memset(out, 'Z', sizeof(out));
  diagnostics::format_text(out, size,
                           count >= 255
                               ? diagnostics::tr("Seen %d times or more.")
                               : diagnostics::trn("Seen %d time.", "Seen %d times.", count),
                           static_cast<int>(count));
  printf("%s\n%s\n", diagnostics::ui_language(), out);
  if (out[size] != 'Z') return 3;
  diagnostics::format_text(out, size, "%s", "é中日…abc");
  puts(out);
  return strcmp(diagnostics::tr("unknown message"), "unknown message") ? 4 : 0;
}
