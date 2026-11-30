// SPDX-License-Identifier: MPL-2.0
#include "theme.hpp"

#include <string.h>

namespace diagnostics {

namespace {

// As NBT Manager's kPalettes, on a panel twice as fine as its frame.
const Palette kBmw = {0x080808, 0xffffff, 0xa9abae, 0xb01414, 0x6a0a0a, 0x2a2a2a,
                      0xff8a80, 0xc82020, 0xf01212, 0x3a3a3a, 0,        0,
                      0,        true,     0x181818, 0x080808};
const Palette kMini = {0x05080c, 0xffffff, 0xa8b4c0, 0x0a7cc4, 0x0a7cc4, 0x1a2430,
                       0x7fd0ff, 0x1296e6, 0x38d8f0, 0x24384c, 0,        0,
                       0,        false,    0x0b1622, 0x06233b};
const Palette kSupra = {0x060606, 0xffffff, 0xb0aeac, 0x7a2606, 0x200a02, 0x242220,
                        0xffa07a, 0x9c3a0c, 0xf85828, 0x7a3a22, 0,        8,
                        4,        false,    0x0c0c0c, 0x060606};

}  // namespace

const Palette& palette(const char* code) {
  if (code && !strcmp(code, "mini")) return kMini;
  if (code && !strcmp(code, "supra")) return kSupra;
  return kBmw;
}

}  // namespace diagnostics
