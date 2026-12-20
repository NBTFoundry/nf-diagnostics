// SPDX-License-Identifier: MPL-2.0
/* choice_test [<folder>]: the units Read all reads (src/choice.cpp) - turning
 * units on and off, the file it keeps, and how it reads files it did not
 * write; saved and loaded again in <folder> (a fresh temporary one). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "choice.hpp"

using namespace diagnostics;

namespace {

int failures = 0, checks = 0;

void check(bool ok, const char* what, int line) {
  ++checks;
  if (!ok) {
    ++failures;
    fprintf(stderr, "choice_test:%d: %s\n", line, what);
  }
}
#define CHECK(x) check((x), #x, __LINE__)

unsigned bit(uint8_t address) {
  for (unsigned i = 0; i < kUnitCount; ++i) {
    if (kUnits[i].address == address) return 1u << i;
  }
  return 0;
}

unsigned parsed(const char* text) {
  unsigned chosen = 0;
  (void)parse_choice(text, strlen(text), &chosen);
  return chosen;
}

bool write_file(const char* path, const char* text) {
  FILE* f = fopen(path, "wb");
  if (!f) return false;
  const bool ok = fwrite(text, 1, strlen(text), f) == strlen(text);
  return fclose(f) == 0 && ok;
}

}  // namespace

int main(int argc, char** argv) {
  // Every unit by default.
  CHECK(kAllUnits == 0x1FF);
  CHECK(chosen_count(kAllUnits) == kUnitCount);
  CHECK(chosen_count(0) == 0);

  // On and off; the last one on stays on; a unit out of range changes nothing.
  unsigned chosen = toggle_unit(kAllUnits, 1);
  CHECK(chosen == (kAllUnits & ~2u));
  CHECK(toggle_unit(chosen, 1) == kAllUnits);
  CHECK(toggle_unit(kAllUnits, kUnitCount) == kAllUnits);
  CHECK(toggle_unit(1u << 3, 3) == 1u << 3);
  CHECK(toggle_unit((1u << 3) | (1u << 5), 3) == 1u << 5);
  CHECK(toggle_unit(0x3FF, 9) == kAllUnits);  // bits past the units are dropped
  CHECK(toggle_unit(kAllUnits, 8) == (kAllUnits & ~bit(0x0D)));  // the tailgate, the last

  // The file: the addresses turned off, in the units' order.
  char text[128];
  CHECK(format_choice(kAllUnits, text, sizeof(text)) == strlen("NBTUNITS1\noff=\n"));
  CHECK(!strcmp(text, "NBTUNITS1\noff=\n"));
  chosen = kAllUnits & ~(bit(0x13) | bit(0x19) | bit(0x01));
  CHECK(format_choice(chosen, text, sizeof(text)) > 0);
  CHECK(!strcmp(text, "NBTUNITS1\noff=13,19,01\n"));
  CHECK(format_choice(kAllUnits & ~bit(0x0D), text, sizeof(text)) > 0);
  CHECK(!strcmp(text, "NBTUNITS1\noff=0d\n"));
  CHECK(parsed(text) == (kAllUnits & ~bit(0x0D)));
  chosen = kAllUnits & ~(bit(0x13) | bit(0x19) | bit(0x01));
  CHECK(format_choice(chosen, text, sizeof(text)) > 0);
  CHECK(parsed(text) == chosen);
  CHECK(format_choice(chosen, text, 10) == 0);  // too small
  CHECK(format_choice(0, text, sizeof(text)) > 0 && parsed(text) == kAllUnits);
  for (unsigned c = 1; c <= kAllUnits; ++c) {  // every choice there is, back as it was
    CHECK(format_choice(c, text, sizeof(text)) > 0 && parsed(text) == c);
  }

  // Files it did not write: what it understands, the rest every unit.
  CHECK(parsed("NBTUNITS1\n") == kAllUnits);
  CHECK(parsed("NBTUNITS1\noff=40\n") == (kAllUnits & ~bit(0x40)));
  CHECK(parsed("NBTUNITS1\noff=7,1A,40\n") == (kAllUnits & ~bit(0x40)));      // addresses not read
  CHECK(parsed("NBTUNITS1\nlater=1\noff=12\n") == (kAllUnits & ~bit(0x12)));  // lines ignored
  CHECK(parsed("NBTUNITS1\noff=12,13,18,19,29,01,30,40,0d\n") == kAllUnits);  // none on: all
  CHECK(parsed("NBTUNITS1\noff=d\n") == (kAllUnits & ~bit(0x0D)));            // one digit
  // A file of 0.12 and older, every unit it read off but the engine: the
  // tailgate, added since, starts on.
  CHECK(parsed("NBTUNITS1\noff=13,18,19,29,01,30,40\n") == (bit(0x12) | bit(0x0D)));
  CHECK(parsed("NBTUNITS1\noff=12") == kAllUnits);                            // cut short
  CHECK(parsed("NBTUNITS1\noff=12,\n") == kAllUnits);                         // malformed
  CHECK(parsed("NBTUNITS1\noff=x\n") == kAllUnits);
  CHECK(parsed("NBTUNITS1\noff=123\n") == kAllUnits);
  CHECK(parsed("NBTUNITS2\noff=12\n") == kAllUnits);  // another format
  CHECK(parsed("") == kAllUnits);
  unsigned out = 0;
  CHECK(!parse_choice("off=12\n", 7, &out) && out == kAllUnits);
  CHECK(!parse_choice(NULL, 0, &out) && out == kAllUnits);

  // Saved and loaded again; without a folder nothing is saved.
  char dir[256];
  if (argc > 1) {
    snprintf(dir, sizeof(dir), "%s", argv[1]);
  } else {
    const char* tmp = getenv("TMPDIR");
    snprintf(dir, sizeof(dir), "%s/choice-test-XXXXXX", tmp && tmp[0] ? tmp : "/tmp");
    if (!mkdtemp(dir)) {
      perror("mkdtemp");
      return 2;
    }
  }
  char path[300];
  snprintf(path, sizeof(path), "%s/units", dir);
  CHECK(load_choice(dir) == kAllUnits);  // nothing saved yet
  CHECK(!save_choice("", chosen) && !save_choice(NULL, chosen) && load_choice("") == kAllUnits);
  CHECK(save_choice(dir, chosen));
  CHECK(load_choice(dir) == chosen);
  struct stat st;
  CHECK(stat(path, &st) == 0 && (st.st_mode & 0777) == 0600);
  CHECK(save_choice(dir, kAllUnits) && load_choice(dir) == kAllUnits);
  CHECK(write_file(path, "garbage\n") && load_choice(dir) == kAllUnits);
  char big[400];
  memset(big, 'a', sizeof(big) - 1);
  big[sizeof(big) - 1] = 0;
  memcpy(big, "NBTUNITS1\n#", 11);
  CHECK(write_file(path, big) && load_choice(dir) == kAllUnits);  // far too long
  char missing[300];
  snprintf(missing, sizeof(missing), "%s/missing", dir);
  CHECK(!save_choice(missing, chosen));  // a folder that is not there
  unlink(path);
  if (argc <= 1) rmdir(dir);

  printf("choice_test: %d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
