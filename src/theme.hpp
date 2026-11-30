// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_THEME_HPP
#define NF_DIAGNOSTICS_THEME_HPP

#include <stdint.h>

namespace diagnostics {

/* The colours and shapes of NBT Manager's own screen, one set per make of
 * car (its src/gui/theme.cpp): the manager names the one it shows in
 * NBT_THEME ("bmw", "mini", "supra") since 0.11.0. */
struct Palette {
  uint32_t background, foreground, muted;
  uint32_t highlight;         // the focused row's fill, at its left
  uint32_t highlight_fade;    // ...and at its right end (a tile: at its bottom)
  uint32_t track;             // the header strip and the scroll bar
  uint32_t action;            // the text of an action or a fault that is not focused
  uint32_t action_highlight;  // the focused row's fill on an action
  uint32_t accent;            // the cursor's bright edge and underline
  uint32_t rule;              // the line under the title
  int radius;                 // rows; -1: a pill
  int edge;                   // the bright edge at the cursor's left, in pixels; 0: none
  int underline;              // the bright line under the cursor, in pixels; 0: none
  bool tiles;                 // rows are dark tiles under a header strip (BMW)
  uint32_t panel;             // a tile that is not selected
  uint32_t deep;              // the page's colour at its bottom
};

/* The palette `code` names; BMW's for NULL or anything else (an older
 * manager, the desktop). */
const Palette& palette(const char* code);

}  // namespace diagnostics

#endif
