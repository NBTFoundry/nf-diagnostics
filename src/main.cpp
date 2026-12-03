// SPDX-License-Identifier: MPL-2.0
/* Diagnostics: the fault codes of the car's main control units, read and
 * cleared through NBT Manager's diagnostics (capability `diag`), on the iDrive
 * screen and on the phone (capability `companion`). The screen is made of
 * LVGL objects (third_party/lvgl) in NBT Manager's look: src/view.cpp builds
 * it, src/display_gl.cpp shows LVGL's buffer in the SDK's window. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "display_gl.hpp"
#include "fault_text.hpp"
#include "i18n.hpp"
#include "frame_timing.hpp"
#include "lvgl.h"
#include "nbt/app/back_gesture.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/lifecycle.hpp"
#include "nbt/app/log.hpp"
#include "nbt/app/video.hpp"
#include "nbt/controller/input.hpp"
#include "phone_page.hpp"
#include "scanner.hpp"
#include "screen.hpp"
#include "theme.hpp"
#include "view.hpp"

namespace {

using diagnostics::Screen;
using diagnostics::UnitResult;

const uint32_t kFrameMs = 16;
/* The panel's size, for a health check: it has no window. */
const int kPanelWidth = 1280, kPanelHeight = 480;

/* Input acts at once, in the order it comes. */
struct Input {
  nbt::app::BackGesture back;
  uint64_t now;
  Screen* screen;
  diagnostics::Scanner* scanner;
  const UnitResult* results;
  bool leave;  // BACK on the list, or a swipe to the right there

  void run(Screen::Request request, unsigned unit) {
    if (request == Screen::kReadAll) scanner->read_all();
    if (request == Screen::kRead) scanner->read(unit);
    if (request == Screen::kClear) scanner->clear(unit);
    if (request == Screen::kClose) leave = true;
    size_t index = 0;
    if (request == Screen::kDetails &&
        diagnostics::code_row(results[unit], screen->code(), &index) == diagnostics::kCodeRow) {
      scanner->details(unit, results[unit].codes[index].dtc);
    }
  }
  void push() {
    unsigned unit = 0;
    if (scanner->available()) run(screen->push(&unit), unit);
  }
  void go_back() { run(screen->back(), 0); }
};

void on_touch(void* context, const nbt::touch::Event& event) {
  Input& in = *static_cast<Input*>(context);
  unsigned unit = 0;
  const Screen::Request request = in.screen->touch(event, &unit);
  // Without diagnostics the screen only says so: a swipe still leaves.
  if (in.scanner->available() || request == Screen::kClose) in.run(request, unit);
}

void on_controller(void* context, const nbt_controller_wire_state& state,
                   const nbt::controller::Event& event) {
  Input* in = static_cast<Input*>(context);
  if (event.rotation) in->screen->turn(event.rotation);
  if (event.pressed & NBT_CONTROLLER_TILT_UP) in->screen->turn(-1);
  if (event.pressed & NBT_CONTROLLER_TILT_DOWN) in->screen->turn(1);
  if (event.pressed & NBT_CONTROLLER_PUSH) in->push();
  // A tap: up a page, and out of the application from the list.
  if (in->back.update((state.keys & NBT_CONTROLLER_BACK) != 0, in->now, false) ==
      nbt::app::BackGesture::kTap) {
    in->go_back();
  }
}

uint32_t tick_ms() {
  return static_cast<uint32_t>(nbt::app::monotonic_ms());
}

void apply_settings(const nbt::app::Lifecycle& lifecycle) {
  nbt::app::log_set_debug(!strcmp(lifecycle.settings().get("debug_log", "off"), "on"));
}

}  // namespace

int main(int argc, char** argv) {
  nbt::app::log_init("diagnostics");
  nbt::app::Lifecycle lifecycle;
  const int started = lifecycle.init(argc, argv);
  if (started != 0) return started;
  nbt::app::log_install_crash_handlers();
  apply_settings(lifecycle);
  diagnostics::set_language(lifecycle.language());
  diagnostics::fault_text_open(lifecycle.assets_dir(), lifecycle.language());

  // A health check (after an install or an update) has no screen, no input
  // and asks the car nothing.
  nbt::app::VideoEgl video;
  const bool user = lifecycle.is_user_mode();
  if (user) {
    const nbt::app::VideoConfig window = {diagnostics::tr("Diagnostics"), kPanelWidth,
                                          kPanelHeight};
    if (!video.init(lifecycle.surface_id(), &window)) {
      nbt::app::log_info("no window: the car will not show it");
      return 1;
    }
  }
  const int width = user ? video.window_width() : kPanelWidth;
  const int height = user ? video.window_height() : kPanelHeight;
  diagnostics::Scanner scanner;
  diagnostics::PhonePage phone;
  if (user) {
    nbt::app::log_info("diagnostics %s, phone page %s", scanner.start() ? "on" : "not granted",
                       phone.init() ? "on" : "off");
  }

  // LVGL, the screen and one frame: also in a health check, off screen, so
  // the check covers them.
  UnitResult results[diagnostics::kUnitCount];
  diagnostics::CodeDetails details;
  diagnostics::clear_details(&details);
  uint64_t version = scanner.snapshot(results, &details);
  diagnostics::install_lvgl_log();
  lv_init();
  lv_tick_set_cb(&tick_ms);
  diagnostics::DisplayGl display;
  Screen screen(results, &details, width, height);
  diagnostics::View view(diagnostics::palette(getenv("NBT_THEME")));
  if (!display.init(width, height, user)) {
    nbt::app::log_info("the screen could not be built (%dx%d)", width, height);
    return 1;
  }
  (void)view.show(screen, results, version, !user || scanner.available(), false);
  lv_refr_now(NULL);
  if (display.take_frame() && user) {
    display.draw(width, height);
    video.swap();
  }
  if (!user) {  // the health check: the desktop's and the car's must be equal (make vm-test)
    nbt::app::log_info("first frame %08x", display.digest());
  }
  nbt::app::log_info("ready, %dx%d, caps %s", width, height, lifecycle.bridge_caps());
  if (!lifecycle.send_ready()) return 1;

  nbt::controller::Input controller;
  nbt::touch::Pointer pointer;
  Input input;
  input.now = 0;
  input.screen = &screen;
  input.scanner = &scanner;
  input.results = results;
  input.leave = false;
  diagnostics::FrameTiming timing(kFrameMs);
  while (!lifecycle.stopping()) {
    const uint64_t now = nbt::app::monotonic_ms();
    input.now = now;
    version = scanner.snapshot(results, &details);
    screen.settle();
    pointer.poll(lifecycle.touch_fd(), width, height, &on_touch, &input);
    if (lifecycle.controller_fd() >= 0) {
      controller.poll(lifecycle.controller_fd(), &on_controller, &input);
    }
    if (input.back.poll(now) == nbt::app::BackGesture::kLongHold) {
      nbt::app::log_info("BACK held: closing");
      lifecycle.request_stop();
    }
    nbt::app::HostEvent event;
    while (user && video.poll_event(&event)) {  // the desktop build's window
      if (event.type == nbt::app::HostEvent::kClose) lifecycle.request_stop();
      if (event.type != nbt::app::HostEvent::kKeyDown) continue;
      if (event.key == nbt::app::kHostKeyEscape) lifecycle.request_stop();
      if (event.key == nbt::app::kHostKeyUp) screen.turn(-1);
      if (event.key == nbt::app::kHostKeyDown) screen.turn(1);
      if (event.key == nbt::app::kHostKeyReturn) input.push();
      if (event.key == nbt::app::kHostKeyBackspace) input.go_back();
    }
    if (input.leave) {
      nbt::app::log_info("BACK: closing");
      lifecycle.request_stop();
    }

    version = scanner.snapshot(results, &details);
    screen.settle();
    const bool busy = scanner.busy();
    unsigned unit = 0;
    uint32_t dtc = 0;
    switch (phone.next(&unit, &dtc)) {
      case diagnostics::PhonePage::kReadAll:
        scanner.read_all();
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
    phone.show(results, details, busy);  // written only when it changed

    char status[25];
    diagnostics::overall(results, busy, true, status, sizeof(status));  // at most 24
    bool changed = false;
    lifecycle.tick(now, status, &changed);
    if (changed) apply_settings(lifecycle);
    (void)lifecycle.consume_show_requested();

    (void)view.show(screen, results, version, !user || scanner.available(), busy);
    const uint64_t drawing = diagnostics::FrameTiming::now_us();
    lv_timer_handler();
    if (display.take_frame() && user) {
      const uint64_t drawn = diagnostics::FrameTiming::now_us();
      display.draw(width, height);
      video.swap();
      timing.frame(drawing, drawn, diagnostics::FrameTiming::now_us());
    }
    const uint64_t spent = nbt::app::monotonic_ms() - now;
    usleep(static_cast<useconds_t>((spent < kFrameMs ? kFrameMs - spent : 1) * 1000));
  }

  nbt::app::log_stage("closing");
  lifecycle.send_ready();
  const bool scanner_stopped = scanner.stop(1200);
  display.shutdown();
  lv_deinit();
  diagnostics::fault_text_close();
  video.shutdown();
  if (!scanner_stopped) {
    nbt::app::log_info("scanner: still busy while closing; finishing exit");
    lifecycle.close_fds();
    fflush(NULL);
    _exit(0);
  }
  lifecycle.close_fds();
  return 0;
}
