// SPDX-License-Identifier: MPL-2.0
#include "fault_text.hpp"
#include <stdio.h>
#include <stdlib.h>
namespace nbt { namespace app { void log_info(const char*, ...) {} } }
int main(int argc, char** argv) {
  if (argc != 5) return 2;
  diagnostics::fault_text_open(argv[1], argv[2]);
  const char* text = diagnostics::fault_title(strtoul(argv[3], NULL, 16), strtoul(argv[4], NULL, 16));
  printf("%s\n%s\n", diagnostics::fault_language(), text ? text : "<missing>");
  diagnostics::fault_text_close();
  return 0;
}
