// SPDX-License-Identifier: MPL-2.0
#include "view.hpp"
#include "i18n.hpp"

#include <stdio.h>
#include <string.h>

#include "lvgl.h"
#include "fault_text.hpp"
#include "nbt/app/log.hpp"

extern "C" {
extern const lv_font_t fault_font_latin_20, fault_font_latin_24, fault_font_latin_28;
extern const lv_font_t fault_font_sc_20, fault_font_sc_24, fault_font_sc_28;
extern const lv_font_t fault_font_jp_20, fault_font_jp_24, fault_font_jp_28;
}

namespace diagnostics {

namespace {

lv_font_t title_font;
const lv_font_t* const kTitleFont = &title_font;
lv_font_t row_font, text_font;
const lv_font_t* const kRowFont = &row_font;
const lv_font_t* const kTextFont = &text_font;
// Columns of a row, from its text's left edge: a unit's role, a code's state.
const int kSecond = 150, kRightWidth = 320, kScrollbar = 6;

void log_print(lv_log_level_t level, const char* text) {
  (void)level;
  const size_t length = strcspn(text, "\n");
  nbt::app::log_info("lvgl: %.*s", static_cast<int>(length), text);
}

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t color, lv_opa_t opa,
              int radius) {
  lv_obj_t* obj = lv_obj_create(parent);
  if (!obj) return NULL;
  lv_obj_remove_style_all(obj);
  lv_obj_set_pos(obj, x, y);
  lv_obj_set_size(obj, w, h);
  lv_obj_set_scrollable(obj, false);
  if (opa != LV_OPA_TRANSP) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, opa, 0);
    lv_obj_set_style_radius(obj, radius, 0);
  }
  return obj;
}

/* One line, cut with dots at `width`. */
lv_obj_t* label(lv_obj_t* parent, const char* text, const lv_font_t* font, uint32_t color, int x,
                int y, int width, bool right = false) {
  lv_obj_t* l = parent && width > 0 && text[0] ? lv_label_create(parent) : NULL;
  if (!l) return NULL;
  lv_obj_remove_style_all(l);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(l, width, lv_font_get_line_height(font));
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  if (right) lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
  lv_label_set_text(l, text);
  lv_obj_set_pos(l, x, y);
  return l;
}

int corner(const Palette& c, int height) {
  return c.radius < 0 || c.radius > height / 2 ? height / 2 : c.radius;
}

/* A row's body, as the manager's draw::row: a dark tile (BMW) or nothing,
 * and when focused its fill, fading, with the look's bright edges. */
lv_obj_t* row_body(const Palette& c, lv_obj_t* parent, int x, int y, int w, int h, bool focus,
                   bool action) {
  lv_obj_t* body = box(parent, x, y, w, h,
                       !focus   ? c.panel
                       : action ? c.action_highlight
                                : c.highlight,
                       focus || c.tiles ? LV_OPA_COVER : LV_OPA_TRANSP, corner(c, h));
  if (!body || !focus) return body;
  lv_obj_set_style_clip_corner(body, true, 0);
  lv_obj_set_style_bg_grad_color(body, lv_color_hex(c.highlight_fade), 0);
  lv_obj_set_style_bg_grad_dir(body, c.tiles ? LV_GRAD_DIR_VER : LV_GRAD_DIR_HOR, 0);
  if (c.tiles) box(body, 0, 0, w, 2, 0xffffff, LV_OPA_30, 0);  // light on its top edge
  if (c.edge) box(body, 0, 0, c.edge, h, c.accent, LV_OPA_COVER, 0);
  if (c.underline) box(body, 0, h - c.underline, w, c.underline, c.accent, LV_OPA_COVER, 0);
  return body;
}

/* The rows of a page: `first` to the last that fits, a scroll bar when there
 * are more. */
struct Rows {
  const Palette& c;
  const Layout& l;
  lv_obj_t* screen;
  int first, focus, count, width;

  Rows(const Palette& colors, const Screen& screen_state, lv_obj_t* parent)
      : c(colors),
        l(screen_state.where()),
        screen(parent),
        first(screen_state.first()),
        focus(screen_state.focus()),
        count(screen_state.items()),
        width(0) {
    const bool more = count > l.visible;
    width = l.width - l.margin - (more ? kScrollbar + 10 : 0);
    if (!more) return;
    const int track_h = l.visible * l.row - 4, x = l.width - l.margin / 2 - kScrollbar;
    int thumb = track_h * l.visible / count;
    if (thumb < 24) thumb = 24;
    box(screen, x, l.list_top, kScrollbar, track_h, c.track, LV_OPA_COVER, kScrollbar / 2);
    box(screen, x, l.list_top + (track_h - thumb) * first / (count - l.visible), kScrollbar, thumb,
        c.muted, LV_OPA_COVER, kScrollbar / 2);
  }

  /* Row `index`: its texts, or NULL when it is not in sight. `fault`: the
   * right text in the look's warning colour; `small`: the left text in the
   * smaller font, for a sentence. */
  void add(int index, bool action, const char* left, const char* second, const char* right,
           bool fault = false, bool small = false) const {
    if (index < first || index >= first + l.visible) return;
    const bool focused = index == focus;
    const int h = l.row - 4, inset = 18 + c.edge;
    lv_obj_t* body = row_body(c, screen, l.margin / 2, l.list_top + (index - first) * l.row, width,
                              h, focused, action);
    if (!body) return;
    const int small_y = (h - lv_font_get_line_height(kTextFont)) / 2;
    const int y = small ? small_y : (h - lv_font_get_line_height(kRowFont)) / 2;
    const int right_x = width - inset - kRightWidth;
    label(body, left, small ? kTextFont : kRowFont, !focused && action ? c.action : c.foreground,
          inset, y,
          (second  ? kSecond
           : right ? right_x
                   : width - inset) -
              inset - 8);
    if (second) {
      label(body, second, kTextFont, focused ? c.foreground : c.muted, inset + kSecond, small_y,
            right_x - inset - kSecond - 8);
    }
    if (right) {
      label(body, right, kTextFont,
            focused ? c.foreground
            : fault ? c.action
                    : c.muted,
            right_x, small_y, kRightWidth, true);
    }
  }
};

/* The page behind every screen: its colours, the header strip with the
 * title and, at its right, a short state; then one line of text. */
void page(const Palette& c, const Layout& l, lv_obj_t* screen, const char* title, const char* state,
          const char* info) {
  lv_obj_clean(screen);
  lv_obj_set_scrollable(screen, false);
  lv_obj_set_style_bg_color(screen, lv_color_hex(c.background), 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_grad_color(screen, lv_color_hex(c.deep), 0);
  lv_obj_set_style_bg_grad_dir(screen, c.deep == c.background ? LV_GRAD_DIR_NONE : LV_GRAD_DIR_VER,
                               0);
  int title_x = l.margin;
  if (c.tiles) {  // the strip, and four squares before the title, one lit
    box(screen, 0, 0, l.width, l.header, c.track, LV_OPA_COVER, 0);
    const int square = 10, top = (l.header - 2 * square - 4) / 2;
    for (int i = 0; i < 4; ++i) {
      box(screen, l.margin + (i % 2) * (square + 4), top + (i / 2) * (square + 4), square, square,
          i == 0 ? c.accent : c.muted, i == 0 ? LV_OPA_COVER : LV_OPA_50, 2);
    }
    title_x += 2 * square + 4 + 16;
  }
  lv_obj_t* line =
      box(screen, c.tiles ? 0 : l.margin, l.header, l.width - (c.tiles ? 0 : 2 * l.margin),
          c.tiles ? 1 : 2, c.rule, LV_OPA_COVER, 0);
  if (line && !c.tiles) {  // fades to the right
    lv_obj_set_style_bg_grad_color(line, lv_color_hex(c.background), 0);
    lv_obj_set_style_bg_grad_dir(line, LV_GRAD_DIR_HOR, 0);
    lv_obj_set_style_bg_main_stop(line, 150, 0);
  }
  const int state_width = state && state[0] ? 360 : 0;
  label(screen, title, kTitleFont, c.foreground, title_x,
        (l.header - lv_font_get_line_height(kTitleFont)) / 2,
        l.width - l.margin - title_x - state_width);
  if (state_width) {
    label(screen, state, kTextFont, c.muted, l.width - l.margin - state_width,
          (l.header - lv_font_get_line_height(kTextFont)) / 2, state_width, true);
  }
  label(screen, info, kTextFont, c.muted, l.margin, l.info_y, l.width - 2 * l.margin);
}

}  // namespace

void install_lvgl_log() {
  lv_log_register_print_cb(&log_print);
}

View::View(const Palette& colors)
    : c_(colors),
      drawn_(false),
      version_(0),
      page_(-1),
      focus_(-1),
      first_(-1),
      items_(-1),
      available_(false),
      busy_(false) {
  title_font = lv_font_montserrat_28;
  row_font = lv_font_montserrat_24;
  text_font = lv_font_montserrat_20;
  const char* language = ui_language();
  title_font.fallback = !strcmp(language, "zh")   ? &fault_font_sc_28
                        : !strcmp(language, "ja") ? &fault_font_jp_28
                                                  : &fault_font_latin_28;
  row_font.fallback = !strcmp(language, "zh")   ? &fault_font_sc_24
                      : !strcmp(language, "ja") ? &fault_font_jp_24
                                                : &fault_font_latin_24;
  text_font.fallback = !strcmp(language, "zh")   ? &fault_font_sc_20
                       : !strcmp(language, "ja") ? &fault_font_jp_20
                                                 : &fault_font_latin_20;
}

bool View::show(const Screen& screen, const UnitResult* results, uint64_t version, bool available,
                bool busy) {
  if (drawn_ && version == version_ && screen.page() == page_ && screen.focus() == focus_ &&
      screen.first() == first_ && screen.items() == items_ && available == available_ &&
      busy == busy_) {
    return false;
  }
  drawn_ = true;
  version_ = version;
  page_ = screen.page();
  focus_ = screen.focus();
  first_ = screen.first();
  items_ = screen.items();
  available_ = available;
  busy_ = busy;
  lv_obj_t* root = lv_screen_active();
  if (!available) {
    page(c_, screen.where(), root, tr("Diagnostics"), NULL,
         tr("NBT Manager gives this application no diagnostics: update NBT Manager."));
    return true;
  }
  char info[384], hint[256];
  switch (screen.page()) {
    case Screen::kList:
      overall(results, busy, false, info, sizeof(info));
      advice(results, hint, sizeof(hint));
      if (hint[0] && !busy) {
        const size_t used = strlen(info);
        format_text(info + used, sizeof(info) - used, " %s", hint);
      }
      page(c_, screen.where(), root, tr("Diagnostics"), busy ? tr("reading...") : NULL, info);
      list(screen, results);
      break;
    case Screen::kUnit: {
      char title[48], state[32];
      const Unit& u = kUnits[screen.unit()];
      format_text(title, sizeof(title), "%s - %s", u.name, tr(u.role));
      summary(results[screen.unit()], state, sizeof(state));
      explain(results[screen.unit()], info, sizeof(info));
      page(c_, screen.where(), root, title, state, info);
      unit(screen, results[screen.unit()]);
      break;
    }
    case Screen::kCode: {
      CodePage code;
      if (!code_page(kUnits[screen.unit()], results[screen.unit()], screen.code(), screen.details(),
                     &code)) {
        page(c_, screen.where(), root, tr("Diagnostics"), NULL, "");  // settle() leaves it
        break;
      }
      page(c_, screen.where(), root, code.title, code.state, code.info);
      this->code(screen, code);
      break;
    }
    case Screen::kConfirm: {
      const Unit& u = kUnits[screen.unit()];
      format_text(info, sizeof(info),
                  tr("Clear every fault code of %s (%s)? Only while the car stands still."), u.name,
                  tr(u.role));
      page(c_, screen.where(), root, tr("Clear fault codes"), NULL, info);
      confirm(screen);
      break;
    }
  }
  return true;
}

void View::list(const Screen& screen, const UnitResult* results) const {
  const Rows rows(c_, screen, lv_screen_active());
  rows.add(0, true, tr("Read all units"), NULL, NULL);
  for (unsigned i = 0; i < kUnitCount; ++i) {
    char text[32];
    summary(results[i], text, sizeof(text));
    rows.add(static_cast<int>(1 + i), false, kUnits[i].name, tr(kUnits[i].role), text,
             results[i].state == UnitResult::kRead && results[i].total);
  }
}

void View::unit(const Screen& screen, const UnitResult& result) const {
  const Rows rows(c_, screen, lv_screen_active());
  rows.add(0, true, tr("Read again"), NULL, NULL);
  rows.add(1, true, tr("Clear codes"), NULL, NULL);
  const int codes = screen.code_rows();
  for (int i = 0; i < codes; ++i) {
    size_t at = 0;
    char code[7], note[384];
    switch (code_row(result, i, &at)) {
      case kCodeRow:
        format_code(result.codes[at].dtc, code);
        code_note(kUnits[screen.unit()], result.codes[at], note, sizeof(note));
        rows.add(2 + i, false, code, note, code_state(result.codes[at].status),
                 (result.codes[at].status & 0x01) != 0);
        break;
      case kMoreRow: {
        char more[32];
        format_text(more, sizeof(more), tr("and %u more"),
                    static_cast<unsigned>(result.total - result.count));
        rows.add(2 + i, false, more, NULL, NULL);
        break;
      }
      case kObdRow: {
        const ObdCode& obd = result.obd_codes[at];
        const ObdEntry* entry = obd_lookup(obd.code);
        char kinds[32], state[40];
        format_obd(obd.code, code);
        obd_kinds(obd.kinds, kinds, sizeof(kinds));
        format_text(state, sizeof(state), "OBD %s", kinds);
        rows.add(2 + i, false, code, entry ? obd_title(*entry) : tr("code of the car's maker"),
                 state, (obd.kinds & (kObdStored | kObdPermanent)) != 0);
        break;
      }
      case kNoRow:
        break;
    }
  }
}

void View::code(const Screen& screen, const CodePage& page) const {
  const Rows rows(c_, screen, lv_screen_active());
  for (int i = 0; i < page.lines; ++i) rows.add(i, false, page.line[i], NULL, NULL, false, true);
}

void View::confirm(const Screen& screen) const {
  const Rows rows(c_, screen, lv_screen_active());
  rows.add(0, false, tr("No"), NULL, NULL);
  rows.add(1, true, tr("Yes, clear them"), NULL, NULL);
}

}  // namespace diagnostics
