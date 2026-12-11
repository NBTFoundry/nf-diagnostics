// SPDX-License-Identifier: MPL-2.0
#include "choice.hpp"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace diagnostics {

namespace {

const char kMagic[] = "NBTUNITS1\n";
const char kOff[] = "off=";
// The file is small: the magic and eight addresses.
enum { kFileMax = 256 };

int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

/* The bit of the unit at `address`, 0 for an address not read. */
unsigned unit_bit(unsigned address) {
  for (unsigned i = 0; i < kUnitCount; ++i) {
    if (kUnits[i].address == address) return 1u << i;
  }
  return 0;
}

/* "13,19" (up to the line's end) into the bits to turn off; false when it
 * is not a list of one- or two-digit hexadecimal addresses. */
bool parse_off(const char* p, const char* end, unsigned* off) {
  while (p < end) {
    unsigned address = 0;
    int digits = 0;
    for (; p < end && hex_digit(*p) >= 0; ++p, ++digits) {
      address = address * 16 + static_cast<unsigned>(hex_digit(*p));
    }
    if (digits < 1 || digits > 2) return false;
    *off |= unit_bit(address);
    if (p < end && *p++ != ',') return false;
    if (p == end && p[-1] == ',') return false;
  }
  return true;
}

}  // namespace

unsigned chosen_count(unsigned chosen) {
  unsigned n = 0;
  for (unsigned i = 0; i < kUnitCount; ++i) n += (chosen >> i) & 1u;
  return n;
}

unsigned toggle_unit(unsigned chosen, unsigned unit) {
  chosen &= kAllUnits;
  if (unit >= kUnitCount) return chosen;
  const unsigned next = chosen ^ (1u << unit);
  return next ? next : chosen;
}

bool parse_choice(const char* text, size_t size, unsigned* chosen) {
  *chosen = kAllUnits;
  const size_t magic = sizeof(kMagic) - 1;
  if (!text || size < magic || memcmp(text, kMagic, magic)) return false;
  unsigned off = 0;
  const char* p = text + magic;
  const char* const end = text + size;
  while (p < end) {
    const char* eol = static_cast<const char*>(memchr(p, '\n', static_cast<size_t>(end - p)));
    if (!eol) return false;  // cut short
    const size_t n = sizeof(kOff) - 1;
    if (static_cast<size_t>(eol - p) >= n && !memcmp(p, kOff, n) && !parse_off(p + n, eol, &off)) {
      return false;
    }
    p = eol + 1;
  }
  const unsigned on = kAllUnits & ~off;
  *chosen = on ? on : static_cast<unsigned>(kAllUnits);
  return true;
}

size_t format_choice(unsigned chosen, char* out, size_t size) {
  chosen &= kAllUnits;
  if (!chosen) chosen = kAllUnits;
  size_t at = 0;
  int n = snprintf(out, size, "%s%s", kMagic, kOff);
  if (n < 0 || static_cast<size_t>(n) >= size) return 0;
  at = static_cast<size_t>(n);
  bool first = true;
  for (unsigned i = 0; i < kUnitCount; ++i) {
    if (chosen & (1u << i)) continue;
    n = snprintf(out + at, size - at, "%s%02x", first ? "" : ",", kUnits[i].address);
    if (n < 0 || static_cast<size_t>(n) >= size - at) return 0;
    at += static_cast<size_t>(n);
    first = false;
  }
  if (at + 2 > size) return 0;
  out[at++] = '\n';
  out[at] = 0;
  return at;
}

unsigned load_choice(const char* dir) {
  unsigned chosen = kAllUnits;
  if (!dir || !dir[0]) return chosen;
  char path[512];
  if (snprintf(path, sizeof(path), "%s/units", dir) >= static_cast<int>(sizeof(path)))
    return chosen;
  const int fd = open(path, O_RDONLY);
  if (fd < 0) return chosen;
  char text[kFileMax];
  size_t size = 0;
  for (;;) {
    const ssize_t got = read(fd, text + size, sizeof(text) - size);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) break;
    size += static_cast<size_t>(got);
    if (size == sizeof(text)) break;
  }
  close(fd);
  if (size == sizeof(text)) return chosen;  // not ours: far too long
  (void)parse_choice(text, size, &chosen);
  return chosen;
}

bool save_choice(const char* dir, unsigned chosen) {
  if (!dir || !dir[0]) return false;
  char text[kFileMax], path[512], fresh[520];
  const size_t size = format_choice(chosen, text, sizeof(text));
  if (!size) return false;
  if (snprintf(path, sizeof(path), "%s/units", dir) >= static_cast<int>(sizeof(path))) return false;
  snprintf(fresh, sizeof(fresh), "%s.new", path);
  const int fd = open(fresh, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) return false;
  size_t done = 0;
  while (done < size) {
    const ssize_t put = write(fd, text + done, size - done);
    if (put < 0 && errno == EINTR) continue;
    if (put <= 0) break;
    done += static_cast<size_t>(put);
  }
  const bool written = done == size && fsync(fd) == 0;
  if (close(fd) != 0 || !written || rename(fresh, path) != 0) {
    unlink(fresh);
    return false;
  }
  return true;
}

}  // namespace diagnostics
