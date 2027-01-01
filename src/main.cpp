// SPDX-License-Identifier: MPL-2.0
/* Diagnostics: the fault codes of the car's main control units, read and
 * cleared through NBT Manager's diagnostics (capability `diag`), on the iDrive
 * screen and on the phone (capability `companion`). The screen is drawn by the
 * NBT App SDK's UI kit (nbt/ui/, LVGL 9) in NBT Manager's look, its theme and
 * language: src/screen.cpp fills its pages. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "choice.hpp"
#include "fault_fonts.hpp"
#include "fault_text.hpp"
#include "i18n.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/lifecycle.hpp"
#include "nbt/app/log.hpp"
#include "nbt/ui/window.hpp"
#include "phone_page.hpp"
#include "scanner.hpp"
#include "screen.hpp"

/* src/fonts (make text): the Chinese, Japanese and Korean characters of text/, on the
 * kit's Latin fonts. */
extern "C" const nbt_ui_font_set diagnostics_fonts;

namespace {

using diagnostics::Screen;
using diagnostics::UnitResult;

void apply_settings(const nbt::app::Lifecycle& lifecycle) {
  nbt::app::log_set_debug(!strcmp(lifecycle.settings().get("debug_log", "off"), "on"));
}

/* "on: DME, EGS...; off: DME2, VTG" for the log. */
void log_choice(const char* what, unsigned chosen) {
  char on[64] = "", off[64] = "";
  for (unsigned i = 0; i < diagnostics::kUnitCount; ++i) {
    char* list = (chosen >> i) & 1u ? on : off;
    const size_t n = strlen(list);
    snprintf(list + n, sizeof(on) - n, "%s%s", n ? " " : "", diagnostics::kUnits[i].name);
  }
  nbt::app::log_info("units to read%s: %u of %u (on: %s; off: %s)", what,
                     diagnostics::chosen_count(chosen),
                     static_cast<unsigned>(diagnostics::kUnitCount), on, off[0] ? off : "none");
}

/* Turns `unit` on or off for Read all and keeps the choice in the
 * application's folder. */
void toggle(unsigned* chosen, unsigned unit, const nbt::app::Lifecycle& lifecycle) {
  const unsigned next = diagnostics::toggle_unit(*chosen, unit);
  if (next == *chosen) {
    nbt::app::log_info("units to read: %s stays on (the last one)", diagnostics::kUnits[unit].name);
    return;
  }
  *chosen = next;
  /* The heartbeat goes on while a slow disk takes its time: a tick set then ended Diagnostics. */
  const nbt::app::Lifecycle::Beat beat(lifecycle);
  const bool saved = diagnostics::save_choice(lifecycle.data_dir(), next);
  log_choice(saved ? "" : " (not saved)", next);
}

/* A health check draws each page once, off screen, so the check covers
 * them; their digests go to the log (make vm-test: the car's must be equal). */
void draw_all(nbt::ui::Window& window, const UnitResult* results,
              const diagnostics::CodeDetails* details, uint64_t now) {
  const char* const names[] = {"list", "unit", "question", "choice"};
  const unsigned chosen = diagnostics::kAllUnits;
  for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
    Screen screen(results, details, &chosen);
    if (i == 1 || i == 2) screen.open_unit(0);
    if (i == 2) screen.ask();
    if (i == 3) screen.open_choice();
    nbt::ui::Page page;
    screen.fill(page, 0, true, false);
    window.show(page, now);
    nbt::app::log_info("page %s %08x", names[i], window.frame().digest());
  }
}

}  // namespace

int main(int argc, char** argv) {
  nbt::app::log_init("diagnostics");
  nbt::app::Lifecycle lifecycle;
  const int started = lifecycle.init(argc, argv);
  if (started != 0) return started;
  nbt::app::log_install_crash_handlers();
  apply_settings(lifecycle);

  // The window on a user launch; a health check (after an install or an
  // update) only draws, off screen, at the panel's size, and asks the car
  // nothing.
  nbt::app::log_stage("window");
  diagnostics::FaultFonts fonts;
  diagnostics::fault_fonts(diagnostics_fonts, &fonts);
  nbt::ui::Window window;
  const nbt::ui::WindowConfig look = {"Diagnostics", 0, 0, false, &fonts.set, 0};
  if (!window.open(lifecycle, look)) return 1;
  const bool user = window.has_window();
  diagnostics::Scanner scanner;
  diagnostics::PhonePage phone;
  // The units Read all reads, as the driver chose them last (every unit at first).
  unsigned chosen = diagnostics::kAllUnits;
  if (user) {
    nbt::app::log_info("diagnostics %s, phone page %s", scanner.start() ? "on" : "not granted",
                       phone.init() ? "on" : "off");
    chosen = diagnostics::load_choice(lifecycle.data_dir());
    log_choice("", chosen);
  }

  UnitResult results[diagnostics::kUnitCount];
  diagnostics::CodeDetails details;
  diagnostics::clear_details(&details);
  uint64_t version = scanner.snapshot(results, &details);
  if (!user) draw_all(window, results, &details, nbt::app::monotonic_ms());
  nbt::app::log_info("ready, %dx%d, caps %s", window.width(), window.height(),
                     lifecycle.bridge_caps());
  if (!lifecycle.send_ready()) return 1;
  nbt::app::log_stage("running");

  Screen screen(results, &details, &chosen);
  nbt::ui::Page page;
  const bool available = !user || scanner.available();
  bool titles_asked = false;
  while (!lifecycle.stopping()) {
    const uint64_t now = nbt::app::monotonic_ms();
    window.poll(now);
    version = scanner.snapshot(results, &details);
    screen.settle();
    screen.fill(page, version, available, scanner.busy());
    for (nbt::ui::NavEvent event; window.next(now, &event);) {
      const nbt::ui::Action action = window.handle(page, event);
      if (action.kind == nbt::ui::Action::kQuit) {
        nbt::app::log_info("BACK held: closing");
        lifecycle.request_stop();
        break;
      }
      unsigned unit = 0;
      const Screen::Request request = screen.act(page, action, &unit);
      if (request == Screen::kReadAll) scanner.read_all(chosen);
      if (request == Screen::kToggle) toggle(&chosen, unit, lifecycle);
      if (request == Screen::kRead) scanner.read(unit);
      if (request == Screen::kClear) scanner.clear(unit);
      if (request == Screen::kDetails) {
        size_t index = 0;
        if (diagnostics::code_row(results[unit], screen.code(), &index) == diagnostics::kCodeRow) {
          scanner.details(unit, results[unit].codes[index].dtc);
        }
      }
      if (request == Screen::kClose) {
        nbt::app::log_info("BACK: closing");
        lifecycle.request_stop();
        break;
      }
      version = scanner.snapshot(results, &details);
      screen.settle();
      screen.fill(page, version, available, scanner.busy());
    }

    // The phone page goes its own way: its own unit and code shown.
    unsigned unit = 0;
    uint32_t dtc = 0;
    switch (phone.next(&unit, &dtc)) {
      case diagnostics::PhonePage::kReadAll:
        scanner.read_all(chosen);
        break;
      case diagnostics::PhonePage::kToggle:
        toggle(&chosen, unit, lifecycle);
        break;
      case diagnostics::PhonePage::kClear:
        scanner.clear(unit);
        break;
      case diagnostics::PhonePage::kDetails:
        scanner.details(unit, dtc);
        break;
      case diagnostics::PhonePage::kNone:
        break;
    }
    version = scanner.snapshot(results, &details);
    screen.settle();
    const bool busy = scanner.busy();
    phone.show(results, details, busy, chosen);  // written only when it changed

    char status[25];
    diagnostics::status_line(results, busy, status, sizeof(status));  // ASCII, at most 24
    bool changed = false;
    lifecycle.tick(now, status, &changed);
    if (changed) apply_settings(lifecycle);
    (void)lifecycle.consume_show_requested();  // always on screen: nothing to bring forward

    screen.fill(page, version, available, busy);
    window.show(page, now);
    // The fault titles only now, ready sent and the first page shown, and on
    // a thread of their own: unpacking them (tens of megabytes) before ready
    // cost a busy head unit the 5 s NBT Manager gives a start (cars, 0.15.0).
    // No page needs them before a unit was read; a code read before they are
    // there shows "Loading" for its title until then.
    if (!titles_asked) {
      titles_asked = true;
      diagnostics::fault_text_start(lifecycle.assets_dir(), lifecycle.language());
    }
    // The scanner's thread changes the results: look again soon while it
    // works, while the fault titles are read (the codes shown get theirs),
    // and for the phone's taps while it shows the page.
    const bool loading = diagnostics::fault_text_loading();
    window.wait(busy ? 50 : loading || phone.available() ? 100 : 1000);
  }

  nbt::app::log_stage("closing");
  lifecycle.send_ready();
  diagnostics::fault_text_cancel();  // titles still read end at their next step
  const bool scanner_stopped = scanner.stop(1200);
  window.close();
  const bool titles_closed = diagnostics::fault_text_close(800);
  if (!scanner_stopped || !titles_closed) {
    nbt::app::log_info("%s: still busy while closing; finishing exit",
                       scanner_stopped ? "fault titles" : "scanner");
    lifecycle.close_fds();
    // No fflush(NULL): the log is written line by line, and the head unit's C
    // library (picolibc) reads through the null stream.
    _exit(0);
  }
  lifecycle.close_fds();
  return 0;
}
