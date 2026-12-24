// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_FAULT_FONTS_HPP
#define NF_DIAGNOSTICS_FAULT_FONTS_HPP

#include "lvgl.h"
#include "nbt/ui/font_set.h"

namespace diagnostics {

/* The font set pages draw with: the application's (make text: its texts'
 * Chinese, Japanese and Korean characters on the kit's Latin fonts) with, after each
 * line font, the fault titles' (src/fault_fonts, tools/make_title_fonts.py):
 * every character of the title databases, at the line font's sizes, the
 * only ones titles are drawn in (a row's detail, a page's lines). */
struct FaultFonts {
  nbt_ui_font_set set;
  // Per face (nbt_ui_font_set's: Latin, sc, jp, kr, tc) and line size (14 px, 28 px): the
  // face's font and its Latin fallback, copied to end in the titles' font.
  lv_font_t chain[5][2][2];
};

/* Fills `out` from `base`; `out` must outlive the window that draws with it. */
void fault_fonts(const nbt_ui_font_set& base, FaultFonts* out);

}  // namespace diagnostics

#endif
