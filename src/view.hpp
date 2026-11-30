// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_VIEW_HPP
#define NF_DIAGNOSTICS_VIEW_HPP

#include <stdint.h>

#include "screen.hpp"
#include "theme.hpp"
#include "units.hpp"

namespace diagnostics {

/* LVGL's warnings and errors in the application's log; before lv_init(). */
void install_lvgl_log();

/* The screen in LVGL objects, in NBT Manager's look: a header strip with the
 * title, one line of text, then rows with the focused one filled. Built
 * again whenever what it shows changed, as the manager builds its own. */
class View {
 public:
  explicit View(const Palette& colors);
  /* Shows `screen`; true when it drew (the caller then presents a frame).
   * `available`: diagnostics granted; `busy`: a job runs. */
  bool show(const Screen& screen, const UnitResult* results, uint64_t version, bool available,
            bool busy);

 private:
  View(const View&);
  View& operator=(const View&);
  void list(const Screen& screen, const UnitResult* results) const;
  void unit(const Screen& screen, const UnitResult& result) const;
  void confirm(const Screen& screen) const;
  void code(const Screen& screen, const CodePage& page) const;

  const Palette& c_;
  bool drawn_;
  uint64_t version_;
  int page_, focus_, first_, items_;
  bool available_, busy_;
};

}  // namespace diagnostics

#endif
