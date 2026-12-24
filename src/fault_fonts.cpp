// SPDX-License-Identifier: MPL-2.0
#include "fault_fonts.hpp"

extern "C" {
extern const lv_font_t fault_font_latin_14, fault_font_latin_28;
extern const lv_font_t fault_font_sc_14, fault_font_sc_28;
extern const lv_font_t fault_font_jp_14, fault_font_jp_28;
extern const lv_font_t fault_font_kr_14, fault_font_kr_28;
}

namespace diagnostics {

void fault_fonts(const nbt_ui_font_set& base, FaultFonts* out) {
  // The set's sizes: 14, 18, 24, 28, 36, 48; the line font is 14, then 28.
  static const unsigned kLine[2] = {0, 3};
  // Taiwan's titles are English (src/fault_text.cpp).
  const lv_font_t* const titles[5][2] = {{&fault_font_latin_14, &fault_font_latin_28},
                                         {&fault_font_sc_14, &fault_font_sc_28},
                                         {&fault_font_jp_14, &fault_font_jp_28},
                                         {&fault_font_kr_14, &fault_font_kr_28},
                                         {&fault_font_latin_14, &fault_font_latin_28}};
  out->set = base;
  for (unsigned face = 0; face < 5; ++face) {
    for (unsigned size = 0; size < 2; ++size) {
      const lv_font_t* font = base.fonts[face][kLine[size]];
      if (!font) continue;
      lv_font_t* own = &out->chain[face][size][0];
      *own = *font;
      lv_font_t* last = own;
      if (font->fallback) {  // a Chinese, Japanese or Korean font's Latin one
        lv_font_t* latin = &out->chain[face][size][1];
        *latin = *font->fallback;
        own->fallback = latin;
        last = latin;
      }
      last->fallback = titles[face][size];
      out->set.fonts[face][kLine[size]] = own;
    }
  }
}

}  // namespace diagnostics
