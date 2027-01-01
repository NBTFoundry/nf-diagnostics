# SPDX-License-Identifier: MPL-2.0
"""The desktop build as NBT Manager starts it: the health check without a
window, a user launch under Xvfb with the iDrive controller's socket, the
fault codes through a stand-in for NBT Manager's diagnostics and the phone
page; the signed package's declaration; the notices being current."""

import os
from pathlib import Path
import re
import select
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest

from slow_disk import Heartbeat, slow_rename
from test_ui_text import catalog, fill

ROOT = Path(__file__).resolve().parents[1]
APP = Path(os.environ.get("NBT_DIAGNOSTICS_APP", ROOT / "build/nbt-diagnostics-host"))
MGR_DIR = Path(os.environ.get("NBT_MGR_DIR", ROOT.parent / "manager"))
SDK_DIR = Path(os.environ.get("NBT_SDK_DIR", ROOT.parent / "sdk"))
FORM = os.environ.get("NBT_APP_FORM", "module")  # the Makefile's FORM
# NBT Manager's package verifier (make -C ../manager build/nbt-verify).
VERIFY = Path(os.environ.get("NBT_VERIFY", MGR_DIR / "build" / "nbt-verify"))

PUSH, BACK = 1 << 0, 1 << 2  # the SDK's nbt/controller_wire.h

# NBT Manager stops an application that is not ready 5 s after its start. On
# the desktop, where the whole start takes a few hundredths of a second, later
# than this means something slow came back before ready.
READY_LIMIT = 1.0


def ready_within(test, rfd, started, app):
    """The ready byte on `rfd`, as NBT Manager waits for it; the seconds it took."""
    readable, _, _ = select.select([rfd], [], [], 5.0)
    took = time.monotonic() - started
    test.assertEqual(os.read(rfd, 1) if readable else b"", b"R",
                     "it did not signal ready within 5 s")
    test.assertLess(took, READY_LIMIT, app.seen[-20:])
    return took


def controller_state(sequence, keys=0, rotation=0):
    return struct.pack("<BBBBIIi", 0x43, 1, 1, 0, sequence, keys, rotation)


def xvfb():
    r, w = os.pipe()
    proc = subprocess.Popen(
        ["Xvfb", "-displayfd", str(w), "-screen", "0", "1280x480x24", "-nolisten", "tcp"],
        pass_fds=(w,), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.close(w)
    number = b""
    while not number.endswith(b"\n"):
        ready, _, _ = select.select([r], [], [], 10)
        chunk = os.read(r, 1) if ready else b""
        if not chunk:
            break
        number += chunk
    os.close(r)
    return proc, ":" + number.decode().strip()


class App:
    """The application, its log (standard error) read by line."""

    def __init__(self, env, args=(), pass_fds=(), fixed=None):
        full = {k: v for k, v in os.environ.items() if not k.startswith("NBT_")}
        full["NBT_ASSETS_DIR"] = str(ROOT / "data/fault_text/assets")
        full.update(env)
        command = [str(APP), *args]
        if fixed:  # {descriptor number the manager gives: our descriptor}
            items = list(fixed.items())
            base = max(max(fixed.keys()), max(fixed.values()), 20) + 1
            stage = " ".join(f"{base + i}<&{fd} {fd}<&-" for i, (_, fd) in enumerate(items))
            place = " ".join(f"{n}<&{base + i} {base + i}<&-" for i, (n, _) in enumerate(items))
            command = ["bash", "-c", f'exec "$0" "$@" {stage} {place}', *command]
            pass_fds = (*pass_fds, *(fd for _, fd in items))
        self.proc = subprocess.Popen(command, stdout=subprocess.DEVNULL,
                                     stderr=subprocess.PIPE, env=full, pass_fds=pass_fds)
        self.lines, self.seen, self.buf = [], [], b""

    def wait(self, pattern, timeout=20.0):
        regex, deadline = re.compile(pattern), time.monotonic() + timeout
        while True:
            while b"\n" in self.buf:
                raw, self.buf = self.buf.split(b"\n", 1)
                line = raw.decode(errors="replace")
                self.lines.append(line)
                self.seen.append(line)
            for i, line in enumerate(self.lines):
                if regex.search(line):
                    del self.lines[: i + 1]
                    return line
            fd = self.proc.stderr.fileno()
            left = deadline - time.monotonic()
            ready, _, _ = select.select([fd], [], [], max(0.0, left)) if left > 0 else ([], [], [])
            chunk = os.read(fd, 4096) if ready else b""
            if not chunk:
                raise AssertionError(f"no line matching {pattern!r}; saw {self.seen[-30:]!r}")
            self.buf += chunk

    def stop(self, sig=signal.SIGTERM):
        """Sends `sig` (None: only waits for the end) and returns the status."""
        if sig is not None and self.proc.poll() is None:
            self.proc.send_signal(sig)
        _, err = self.proc.communicate(timeout=20)
        self.buf += err
        return self.proc.returncode


@unittest.skipUnless(os.access(APP, os.X_OK), f"{APP} not built")
class CheckLaunchTest(unittest.TestCase):
    def test_reports_ready_without_a_window(self):
        """As NBT Manager runs it after an install or an update: no display,
        ready on --ready-fd, heartbeats, then SIGTERM ends it with status 0."""
        with tempfile.TemporaryDirectory() as data:
            lease_fd = os.open(Path(data) / "lease", os.O_CREAT | os.O_RDWR, 0o600)
            rfd, wfd = os.pipe()
            env = {"NBT_LAUNCH": "check", "NBT_DATA_DIR": data}
            app = App(env, ["--ready-fd", str(wfd), "--lease-fd", str(lease_fd)], (wfd, lease_fd))
            os.close(wfd)
            try:
                app.wait(r"first frame [0-9a-f]{8}")  # make vm-test: the car's must equal it
                app.wait(r"ready, 1280x480")
                for _ in range(2):  # ready, then a heartbeat
                    readable, _, _ = select.select([rfd], [], [], 5.0)
                    self.assertEqual(os.read(rfd, 1) if readable else b"", b"R")
                self.assertEqual(app.stop(), 0, app.seen[-20:])
            finally:
                if app.proc.poll() is None:
                    app.proc.kill()
                os.close(rfd)
                os.close(lease_fd)

    def test_ready_does_not_wait_for_the_fault_titles(self):
        """The fault titles (tens of megabytes to unpack) are read after ready,
        aside: cars stopped 0.15.0 for not being ready within 5 s. Here they
        take for ever (NBT_TEST_FAULT_TITLES_HOLD): ready comes at once, the
        heartbeats go on, the titles follow once they can be read, and a stop
        does not wait for them."""
        for release in (True, False):
            with self.subTest(titles_read=release), tempfile.TemporaryDirectory() as data:
                hold = Path(data) / "hold"
                hold.write_text("")
                lease_fd = os.open(Path(data) / "lease", os.O_CREAT | os.O_RDWR, 0o600)
                rfd, wfd = os.pipe()
                env = {"NBT_LAUNCH": "check", "NBT_DATA_DIR": data, "NBT_LANGUAGE": "fr",
                       "NBT_TEST_FAULT_TITLES_HOLD": str(hold)}
                started = time.monotonic()
                app = App(env, ["--ready-fd", str(wfd), "--lease-fd", str(lease_fd)], (wfd, lease_fd))
                os.close(wfd)
                try:
                    ready_within(self, rfd, started, app)
                    app.wait(r"ready, 1280x480")
                    readable, _, _ = select.select([rfd], [], [], 3.0)  # a heartbeat meanwhile
                    self.assertEqual(os.read(rfd, 1) if readable else b"", b"R")
                    self.assertFalse(any("fault titles" in line for line in app.seen), app.seen)
                    if release:
                        hold.unlink()
                        app.wait(r"fault titles: fr, English available, read in \d+ ms", timeout=5)
                    stopping = time.monotonic()
                    self.assertEqual(app.stop(), 0, app.seen[-20:])
                    self.assertLess(time.monotonic() - stopping, 1.0)
                    self.assertNotIn(b"still busy while closing", app.buf)
                    if not release:
                        self.assertIn(b"fault titles: not read, closing", app.buf)
                finally:
                    if app.proc.poll() is None:
                        app.proc.kill()
                    os.close(rfd)
                    os.close(lease_fd)


@unittest.skipUnless(os.access(APP, os.X_OK), f"{APP} not built")
@unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
class UserLaunchTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="nbt-diagnostics-"))
        self.x, self.display = xvfb()
        self.controller_app, self.controller = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)

    def tearDown(self):
        self.controller_app.close()
        self.controller.close()
        self.x.terminate()
        self.x.wait(timeout=5)
        shutil.rmtree(self.tmp, ignore_errors=True)

    def start(self, **settings):
        env = {
            "NBT_LAUNCH": "user", "DISPLAY": self.display, "LIBGL_ALWAYS_SOFTWARE": "1",
            "NBT_NO_AUDIO": "1", "NBT_DATA_DIR": str(self.tmp),
            "NBT_BRIDGE_CAPS": "show,controller",
            "NBT_CONTROLLER_FD": str(self.controller_app.fileno()),
        }
        env.update({"NBT_SETTING_" + k.upper(): v for k, v in settings.items()})
        app = App(env, pass_fds=(self.controller_app.fileno(),))
        self.addCleanup(lambda: app.proc.poll() is None and app.proc.kill())
        app.wait(r"ready, 1280x480, caps show,controller")
        return app

    def test_it_runs_and_stops_when_asked(self):
        app = self.start(debug_log="on")
        time.sleep(0.5)
        self.assertIsNone(app.proc.poll())
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_long_back_hold_quits(self):
        app = self.start()
        self.controller.send(controller_state(1))  # keys count once all were seen up
        self.controller.send(controller_state(2, BACK))
        app.wait(r"BACK held: closing", timeout=3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])


class FakeDiagnostics(threading.Thread):
    """NBT Manager's side of `diag` (its include/nbt/diag_wire.h): fault codes
    per control unit, no answer from the others, clears refused while
    `moving`; OBD answers per unit and service (`obd`), refused as an NBT
    Manager before bridge 1.13 does with `obd_refused`."""

    def __init__(self, sock, codes, obd=None):
        super().__init__(daemon=True)
        self.sock, self.codes, self.moving, self.asked = sock, codes, False, []
        self.obd = obd or {}  # {ecu: {service: answer}}
        self.obd_refused = False
        self.route = True  # False: no gateway reached
        self.via = 1  # 2: through the head unit's MOST link
        # Seconds the MOST link stays busy after an OBD request no unit
        # answered: every unit is then not reached (car, 1 Dec).
        self.link_busy = 0.0
        self.busy_until = 0.0
        self.stuck = set()  # units whose faults are still there: back at once after a clear

    # A fault's two snapshots in BMW's layout: mileage 45,120 then 46,816 km,
    # time, OBD code P0301 (with a failure type byte), fault class 2, then an
    # identifier of the unit's own (4001, one byte), whose length only the
    # unit knows.
    SNAPSHOTS = {1: "01" "05" "1700" "00b040" "1701" "00001000" "1702" "030100" "1731" "02" "4001" "07",
                 2: "02" "05" "1700" "00b6e0" "1701" "00002000" "1702" "030100" "1731" "02" "4001" "07"}

    def details(self, report, dtc, record):
        """19 06 (occurrences 5, healing counter 40) and 19 04 of any code."""
        head = bytes([0x59, report]) + dtc + b"\x09"
        if report == 0x06:
            return head + bytes.fromhex("010102050328")
        if record == 0xFF:
            return head + b"".join(bytes.fromhex(s) for s in self.SNAPSHOTS.values())
        if record in self.SNAPSHOTS:
            return head + bytes.fromhex(self.SNAPSHOTS[record])
        return bytes([0x7F, 0x19, 0x31])

    def run(self):
        while True:
            try:
                data = self.sock.recv(8192)
            except OSError:
                return
            if len(data) < 7 or data[0] != 0x01:
                return
            ecu, rid = data[1], struct.unpack_from("<H", data, 2)[0]
            uds = data[6:]
            self.asked.append((ecu, uds))
            status, answer = 1, b""  # no answer in time
            if not self.route or time.monotonic() < self.busy_until:
                status = 3
            elif ecu in self.codes and uds == b"\x19\x02\x0d":  # failed, pending, confirmed
                status = 0
                answer = b"\x59\x02\x0d" + b"".join(
                    struct.pack(">I", dtc)[1:] + bytes([st]) for dtc, st in self.codes[ecu])
            elif ecu in self.codes and uds == b"\x14\xff\xff\xff":
                status = 4 if self.moving else 0
                if not self.moving:
                    if ecu not in self.stuck:
                        self.codes[ecu] = []
                        for service in (0x03, 0x07):  # permanent codes stay
                            self.obd.get(ecu, {}).pop(service, None)
                    answer = b"\x54"
            elif ecu in self.codes and len(uds) == 2 and uds[0] == 0x10 and uds[1] in (0x01, 0x03):
                status = 4 if self.moving else 0
                answer = b"" if self.moving else bytes([0x50, uds[1], 0x00, 0x32, 0x01, 0xF4])
            elif len(uds) == 1 and uds[0] in (0x03, 0x07, 0x0A) and self.obd_refused:
                status = 2
            elif len(uds) == 1 and uds[0] in self.obd.get(ecu, {}):
                status, answer = 0, self.obd[ecu][uds[0]]
            elif len(uds) == 1 and ecu in self.obd:
                status, answer = 0, bytes([uds[0] + 0x40, 0])  # none of that kind
            elif ecu in self.codes and len(uds) == 6 and uds[:2] in (b"\x19\x06", b"\x19\x04"):
                status, answer = 0, self.details(uds[1], uds[2:5], uds[5])
            if status == 1 and len(uds) == 1 and self.link_busy:
                self.busy_until = time.monotonic() + self.link_busy
            self.sock.send(struct.pack("<BBHBB", 0x81, ecu, rid, status, self.via) + answer)


@unittest.skipUnless(os.access(APP, os.X_OK), f"{APP} not built")
@unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
class FaultCodesTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="nbt-diagnostics-"))
        self.x, self.display = xvfb()
        self.diag_app, diag = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        # DME: two faults and a code with no fault bit; gearbox: none; DSC: one stored.
        # The engine also gives OBD codes: P0301 stored and pending, P1234
        # (the car maker's) pending, P0420 permanent.
        self.car = FakeDiagnostics(diag, {0x12: [(0x120308, 0x89), (0x2A2A00, 0x08), (0x123456, 0x50)],
                                          0x18: [], 0x29: [(0xD35A20, 0x24)]},
                                   {0x12: {0x03: bytes.fromhex("43010301"),
                                           0x07: bytes.fromhex("470203011234"),
                                           0x0A: bytes.fromhex("4A010420")}})
        self.car.start()
        self.page_fd = os.open(self.tmp / "page", os.O_RDWR | os.O_CREAT, 0o600)
        self.events = self.tmp / "events"
        self.sequence = 0
        self.lines = []

    def tearDown(self):
        self.diag_app.close()
        self.car.sock.close()
        os.close(self.page_fd)
        self.x.terminate()
        self.x.wait(timeout=5)
        shutil.rmtree(self.tmp, ignore_errors=True)

    def page(self):
        """The page, as NBT Manager's worker reads it: until two reads agree. The
        application rewrites it in place, so one read may catch it halfway."""
        last = None
        while True:
            now = (self.tmp / "page").read_bytes()
            if now == last:
                return now.decode()
            last = now

    def tap(self, widget, value=""):
        """The phone's tap, as NBT Manager's worker writes it."""
        self.sequence += 1
        self.lines = (self.lines + [f"{self.sequence}\t{widget}\t{value}\n"])[-16:]
        (self.tmp / "events.new").write_text("".join(self.lines))
        os.rename(self.tmp / "events.new", self.events)

    def wait_page(self, text, timeout=10.0):
        deadline = time.monotonic() + timeout
        while text not in self.page():
            if time.monotonic() > deadline:
                raise AssertionError(f"{text!r} not on the page:\n{self.page()}")
            time.sleep(0.05)

    def has_row(self, text):
        """A row of a list on the page: a tab before it, a tab or the line's end after."""
        page = self.page()
        return f"\t{text}\t" in page or f"\t{text}\n" in page

    def wait_row(self, text, timeout=10.0):
        deadline = time.monotonic() + timeout
        while not self.has_row(text):
            if time.monotonic() > deadline:
                raise AssertionError(f"{text!r} not a row of the page:\n{self.page()}")
            time.sleep(0.05)

    def launch(self, caps, fixed, language="en", assets=None, args=(), extra=None, fds=()):
        env = {
            "NBT_LAUNCH": "user", "DISPLAY": self.display, "LIBGL_ALWAYS_SOFTWARE": "1",
            "NBT_NO_AUDIO": "1", "NBT_DATA_DIR": str(self.tmp), "NBT_BRIDGE_CAPS": caps,
            "NBT_DIAG_FD": "10", "NBT_COMPANION_FD": "11", "NBT_COMPANION_EVENTS": str(self.events),
            "NBT_LANGUAGE": language,
        }
        if assets is not None:
            env["NBT_ASSETS_DIR"] = str(assets)
        env.update(extra or {})
        if "controller" in fixed:
            fixed = dict(fixed)
            fixed[8] = fixed.pop("controller")
            env["NBT_CONTROLLER_FD"] = "8"
        app = App(env, args, fds, fixed=fixed)
        self.addCleanup(lambda: app.proc.poll() is None and app.proc.kill())
        return app

    def test_all_ui_and_fault_details_follow_the_manager_language(self):
        samples = {"en": "Charging pressure", "de": "Ladedruckregelung", "fr": "Régulation",
                   "it": "Regolazione", "es": "Regulación", "zh": "增压", "ja": "チャージ圧",
                   "cs": "Regulace plnicího tlaku", "pl": "Regulacja ciśnienia doładowania",
                   "pt": "Regulação da pressão turbo", "ru": "регулирование давления наддува",
                   "ko": "과급압력 제어", "zh-TW": "Charging pressure"}
        for language in samples:
            with self.subTest(language=language):
                ui = catalog(language)
                self.sequence, self.lines = 0, []
                self.events.write_text("")
                (self.tmp / "page").write_text("")
                app = self.launch("show,diag,companion", {10: self.diag_app.fileno(),
                                  11: self.page_fd}, language=language)
                titles = "en" if language == "zh-TW" else language  # Taiwan's titles are English
                app.wait("ready, 1280x480")  # first: the titles are read after it
                app.wait("fault titles: " + titles + ", English available")
                self.wait_page(ui["not_read_yet"])
                self.assertIn(ui["read_all"], self.page())
                self.tap("read")
                self.wait_page(fill(ui["overall_codes_units"], 3, 2))
                self.tap("units", "u0")
                self.wait_page(samples[language])
                self.tap("codes", "k1120308")
                self.wait_page("title\tDME - 120308\n")
                self.wait_page(fill(ui["seen_times"], 5))
                separator = {"fr": " ", "de": ".", "it": ".", "es": "."}.get(language, ",")
                self.assertIn(fill(ui["seen_between"], "45" + separator + "120", "46" + separator + "816"),
                              self.page())
                self.wait_page(samples[language])
                self.assertIn(fill(ui["phone_state"], ui["state_active"]), self.page())
                self.assertIn(ui["class_next_stop"], self.page())
                self.tap("unit")
                self.wait_page("title\tDME - " + ui["role_engine"] + "\n")
                self.tap("clear0")
                self.wait_page(fill(ui["clear_question"], "DME", ui["role_engine"]))
                self.car.moving = True
                self.tap("yes")
                self.wait_page(ui["explain_not_parked"])
                self.car.moving = False
                self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_start_is_ready_before_the_fault_titles_and_codes_get_theirs_later(self):
        """A user start as NBT Manager makes it (--ready-fd 3 --lease-fd 4, ready
        within 5 s or stopped), on a head unit too busy to unpack the fault
        titles (NBT_TEST_FAULT_TITLES_HOLD keeps them from being read): ready
        comes at once, the heartbeats go on, the codes read meanwhile show
        with "Loading" where their title goes, and the titles fill in once
        read. Before, the titles were read ahead of ready: cars stopped
        Diagnostics 0.15.0 at its start."""
        hold = self.tmp / "hold"
        hold.write_text("")
        lease_fd = os.open(self.tmp / "lease", os.O_CREAT | os.O_RDWR, 0o600)
        self.addCleanup(os.close, lease_fd)
        rfd, wfd = os.pipe()
        self.addCleanup(os.close, rfd)
        started = time.monotonic()
        app = self.launch("show,diag,companion",
                          {3: wfd, 4: lease_fd, 10: self.diag_app.fileno(), 11: self.page_fd},
                          args=["--ready-fd", "3", "--lease-fd", "4"],
                          extra={"NBT_TEST_FAULT_TITLES_HOLD": str(hold)})
        os.close(wfd)
        ready_within(self, rfd, started, app)
        app.wait(r"ready, 1280x480")

        # The first page needs no title; a read meanwhile gives the codes.
        self.wait_page("Not read yet.")
        self.tap("read")
        self.wait_row("DME (engine): 120308 active, 2A2A00 stored, P0301 OBD, P1234 OBD, P0420 OBD")
        self.tap("units", "u0")
        self.wait_row("120308 active, Loading, warning light on")
        self.assertTrue(self.has_row("2A2A00 stored, Loading"), self.page())
        # A code the titles will not name waits for them too, then says its type.
        self.assertTrue(self.has_row("P0301 OBD stored, pending: Cylinder 1 Misfire Detected"))
        self.tap("codes", "k1120308")
        self.wait_page("title\tDME - 120308\n")
        self.wait_page("text\tSeen 5 times.\n")
        self.assertIn("text\tLoading\n", self.page())
        self.assertNotIn("not described here", self.page())

        # Heartbeats while the titles are still not there: NBT Manager stops
        # an application silent for 3 s.
        last, beats = time.monotonic(), 0
        while beats < 3:
            readable, _, _ = select.select([rfd], [], [], 3.0)
            self.assertEqual(os.read(rfd, 1) if readable else b"", b"R", "no heartbeat for 3 s")
            self.assertLess(time.monotonic() - last, 3.0)
            last, beats = time.monotonic(), beats + 1
        self.assertFalse(any("fault titles" in line for line in app.seen), app.seen)
        self.assertIn("text\tLoading\n", self.page())

        # Read at last: the page and the rows shown get their titles.
        hold.unlink()
        app.wait(r"fault titles: en, English available, read in \d+ ms", timeout=5)
        self.wait_page("text\tCharging pressure control, plausibility Pressure too low\n")
        self.assertNotIn("Loading", self.page())
        self.tap("unit")
        self.wait_row("120308 active, Charging pressure control, plausibility Pressure too low, "
                      "warning light on")
        self.assertTrue(
            self.has_row("2A2A00 stored, Charging pressure actuator for VNT 2, activation: "
                         "Short circuit to B+"))
        self.assertNotIn("Loading", self.page())
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_translated_ui_survives_missing_fault_catalogues(self):
        ui = catalog("zh")
        app = self.launch("show,diag,companion", {10: self.diag_app.fileno(),
                          11: self.page_fd}, language="zh", assets=self.tmp / "absent")
        app.wait("fault titles: en, English missing")
        self.wait_page(ui["not_read_yet"])
        self.tap("read")
        self.wait_page(fill(ui["overall_codes_units"], 3, 2))
        self.tap("units", "u0")
        self.wait_page("title\tDME - " + ui["role_engine"] + "\n")
        self.tap("codes", "k1120308")
        self.wait_page(fill(ui["seen_times"], 5))
        self.assertIn(fill(ui["phone_state"], ui["state_active"]), self.page())
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_touch_selects_the_engine_and_keeps_the_clear_confirmation(self):
        sender, reader = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(sender.close)
        self.addCleanup(reader.close)
        app = App({"NBT_LAUNCH": "user", "DISPLAY": self.display, "LIBGL_ALWAYS_SOFTWARE": "1",
                   "NBT_BRIDGE_CAPS": "show,touch,diag", "NBT_DATA_DIR": str(self.tmp),
                   "NBT_TOUCH_FD": "12", "NBT_DIAG_FD": "10"},
                  fixed={10: self.diag_app.fileno(), 12: reader.fileno()})
        self.addCleanup(lambda: app.proc.poll() is None and app.proc.kill())
        app.wait(r"diagnostics on")
        # Open DME (the second row), choose Clear codes (the unit's second
        # row, where DME was), then No in the question; a page drawn after each.
        for seq, (x, y) in enumerate(((100, 210), (100, 210), (400, 300))):
            for phase in (1, 3):  # down, up
                sender.send(struct.pack("<BBBBIHHBBHH", 84, 1, 1, 0, 2 * seq + phase // 3, 1280, 480,
                                        0, phase, x, y))
            app.wait((r"DME: read: state 2, 2 codes", r"DME: clear: asked", r"DME: clear: kept")[seq])
            time.sleep(0.3)
        self.assertEqual(app.stop(), 0)
        self.assertFalse(any(uds.startswith(b"\x14") for _, uds in self.car.asked))

    def test_the_controller_reads_a_unit_and_reads_all(self):
        mine, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(mine.close)
        self.addCleanup(theirs.close)
        app = self.launch("show,controller,diag", {"controller": theirs.fileno(), 10: self.diag_app.fileno()})
        app.wait(r"diagnostics on, phone page off")
        mine.send(controller_state(1))  # keys count once all were seen up
        # The rotation counts detents since the feed started.
        mine.send(controller_state(2, rotation=1))  # to DME
        mine.send(controller_state(3, PUSH, 1))  # opens it: not read yet, so it is read
        app.wait(r"DME: read: state 2, 2 codes")
        mine.send(controller_state(4, 0, 1))
        mine.send(controller_state(5, BACK, 1))
        mine.send(controller_state(6, 0, 1))  # a tap: back to the list, on DME
        mine.send(controller_state(7, 0, 0))  # up to Read all
        mine.send(controller_state(8, PUSH, 0))
        app.wait(r"HKFM: read: state 3, 0 codes")
        self.assertEqual(len([uds for _, uds in self.car.asked if uds[:1] == b"\x19"]), 1 + 9)
        # OBD codes from the units that have them and answered: the engine
        # three times; the gearbox has no OBD answer, so once.
        obd = [(ecu, uds.hex()) for ecu, uds in self.car.asked if len(uds) == 1]
        self.assertEqual(obd, [(0x12, "03"), (0x12, "07"), (0x12, "0a")] * 2 + [(0x18, "03")])
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_units_to_read_on_the_screen(self):
        mine, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(mine.close)
        self.addCleanup(theirs.close)
        app = self.launch("show,controller,diag", {"controller": theirs.fileno(), 10: self.diag_app.fileno()})
        app.wait(r"units to read: 9 of 9 \(on: DME DME2 EGS VTG DSC ACSM EPS BDC HKFM; off: none\)")
        mine.send(controller_state(1))  # keys count once all were seen up
        # Past the units to Units to read (at most 8 rows a turn).
        mine.send(controller_state(2, rotation=5))
        mine.send(controller_state(3, rotation=10))
        mine.send(controller_state(4, PUSH, 10))  # its page, on DME
        mine.send(controller_state(5, 0, 10))
        mine.send(controller_state(6, 0, 11))  # to DME2
        mine.send(controller_state(7, PUSH, 11))  # turned off
        app.wait(r"units to read: 8 of 9 \(on: DME EGS VTG DSC ACSM EPS BDC HKFM; off: DME2\)")
        self.assertEqual((self.tmp / "units").read_text(), "NBTUNITS1\noff=13\n")
        mine.send(controller_state(8, 0, 11))
        mine.send(controller_state(9, BACK, 11))
        mine.send(controller_state(10, 0, 11))  # a tap: back to the list, on Units to read
        mine.send(controller_state(11, 0, 6))  # up to Read 8 of 9 units
        mine.send(controller_state(12, 0, 1))
        mine.send(controller_state(13, PUSH, 1))
        app.wait(r"HKFM: read: state 3, 0 codes")
        time.sleep(0.3)
        read = [ecu for ecu, uds in self.car.asked if uds[:1] == b"\x19"]
        self.assertEqual(sorted(read), sorted([0x12, 0x18, 0x19, 0x29, 0x01, 0x30, 0x40, 0x0D]))
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_units_to_read_from_the_phone_are_kept(self):
        app = self.launch("show,diag,companion", {10: self.diag_app.fileno(), 11: self.page_fd})
        app.wait(r"diagnostics on, phone page on")
        self.wait_page("button\tread\tRead all units\n")
        self.tap("choose")
        self.wait_page("title\tUnits to read\n")
        self.assertIn("text\tRead all reads the units turned on. One always stays on.\n", self.page())
        self.assertIn("list\tpick\tTap a unit to turn it on or off\t9\t0\tu0\tDME (engine): on\t", self.page())
        self.assertTrue(self.has_row("HKFM (tailgate): on"), self.page())
        self.tap("pick", "u1")
        self.wait_row("DME2 (second engine): off")
        self.tap("pick", "u3")
        self.wait_row("VTG (transfer case): off")
        app.wait(r"units to read: 7 of 9 \(on: DME EGS DSC ACSM EPS BDC HKFM; off: DME2 VTG\)")
        self.assertEqual((self.tmp / "units").read_text(), "NBTUNITS1\noff=13,19\n")
        self.tap("back")
        self.wait_page("button\tread\tRead 7 of 9 units\n")
        self.tap("read")
        self.wait_row("DME (engine): 120308 active, 2A2A00 stored, P0301 OBD, P1234 OBD, P0420 OBD")
        app.wait(r"HKFM: read: state 3")
        time.sleep(0.3)
        self.assertEqual({ecu for ecu, _ in self.car.asked} - {0x63}, {0x12, 0x18, 0x29, 0x01, 0x30, 0x40, 0x0D})
        # Left out, a unit is not read: its row says so, and nothing breaks.
        self.assertTrue(self.has_row("DME2 (second engine): not read"), self.page())
        self.assertEqual(app.stop(), 0, app.seen[-20:])

        # Kept for the next start: a file of 0.12, before the tailgate module,
        # with every unit off but the engine; the tailgate starts on.
        (self.tmp / "units").write_text("NBTUNITS1\noff=13,18,19,29,01,30,40,7f\n")
        self.sequence, self.lines = 0, []
        self.events.write_text("")
        app = self.launch("show,diag,companion", {10: self.diag_app.fileno(), 11: self.page_fd})
        app.wait(r"units to read: 2 of 9 \(on: DME HKFM; off: DME2 EGS VTG DSC ACSM EPS BDC\)")
        self.wait_page("button\tread\tRead 2 of 9 units\n")
        self.tap("choose")
        self.tap("pick", "u8")
        app.wait(r"units to read: 1 of 9 \(on: DME; off: DME2 EGS VTG DSC ACSM EPS BDC HKFM\)")
        self.assertEqual((self.tmp / "units").read_text(), "NBTUNITS1\noff=13,18,19,29,01,30,40,0d\n")
        # The last unit on stays on.
        self.tap("pick", "u0")
        app.wait(r"units to read: DME stays on \(the last one\)")
        self.wait_row("DME (engine): on")
        self.assertEqual(app.stop(), 0, app.seen[-20:])

        # A file it cannot read: every unit, as before the choice.
        (self.tmp / "units").write_text("not a choice\n")
        self.sequence, self.lines = 0, []
        self.events.write_text("")
        app = self.launch("show,diag,companion", {10: self.diag_app.fileno(), 11: self.page_fd})
        app.wait(r"units to read: 9 of 9")
        self.wait_page("button\tread\tRead all units\n")
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_unit_turned_off_on_a_slow_disk_keeps_diagnostics_open(self):
        beat = Heartbeat(self.tmp)
        app = self.launch("show,diag,companion", {10: self.diag_app.fileno(), 11: self.page_fd},
                          args=beat.args, extra=slow_rename(self.tmp, 3500), fds=beat.fds)
        beat.started()
        app.wait(r"diagnostics on, phone page on")
        self.wait_page("button\tread\tRead all units\n")
        self.tap("choose")
        self.wait_page("title\tUnits to read\n")
        self.tap("pick", "u1")
        self.wait_row("DME2 (second engine): off")
        self.assertEqual((self.tmp / "units").read_text(), "NBTUNITS1\noff=13\n")
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        beat.join(5)
        self.assertLess(beat.longest, 2.0)

    def test_a_code_opens_on_its_own_page(self):
        mine, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(mine.close)
        self.addCleanup(theirs.close)
        app = self.launch("show,controller,diag", {"controller": theirs.fileno(), 10: self.diag_app.fileno()})
        app.wait(r"diagnostics on, phone page off")
        mine.send(controller_state(1))
        mine.send(controller_state(2, rotation=1))  # to DME
        mine.send(controller_state(3, PUSH, 1))  # opens it: read
        app.wait(r"DME: OBD: 3 codes")
        mine.send(controller_state(4, 0, 3))  # Read again, Clear codes, then the first code
        mine.send(controller_state(5, PUSH, 3))
        # What the unit keeps of the code: logged as it comes, then read.
        app.wait(r"DME: 120308 19 06 FF: status 0, 12 bytes")
        app.wait(r"DME: 120308 19 06 \+0: 590612030809010102050328")
        app.wait(r"DME: 120308 19 04 FF: status 0, 54 bytes")
        # 4001 is the unit's own: each record then alone, until the unit has no more.
        app.wait(r"DME: 120308 19 04 03: status 0, 3 bytes")
        app.wait(r"DME: 120308: seen 5, km 45120-46816, class 2, OBD 030100")
        mine.send(controller_state(6, 0, 3))
        mine.send(controller_state(7, BACK, 3))
        mine.send(controller_state(8, 0, 3))  # back to the unit
        mine.send(controller_state(9, 0, 6))  # down to an OBD code: no request
        mine.send(controller_state(10, PUSH, 6))
        time.sleep(0.5)
        self.assertEqual(sum(1 for _, uds in self.car.asked if uds[:2] in (b"\x19\x04", b"\x19\x06")), 5)
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_an_older_manager_refuses_obd_codes(self):
        self.car.obd_refused = True
        app = self.launch("show,diag,companion", {10: self.diag_app.fileno(), 11: self.page_fd})
        app.wait(r"diagnostics on, phone page")
        self.tap("read")
        app.wait(r"OBD codes: this NBT Manager does not allow them")
        self.wait_row("DME (engine): 120308 active, 2A2A00 stored")
        self.tap("read")
        app.wait(r"BDC: read: state 3")
        time.sleep(0.3)
        # Asked once, then never again.
        self.assertEqual([uds for _, uds in self.car.asked if len(uds) == 1], [b"\x03"])
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_back_on_the_list_leaves_at_once(self):
        mine, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(mine.close)
        self.addCleanup(theirs.close)
        app = self.launch("show,controller,diag", {"controller": theirs.fileno(), 10: self.diag_app.fileno()})
        app.wait(r"diagnostics on, phone page off")
        mine.send(controller_state(1))  # keys count once all were seen up
        mine.send(controller_state(2, rotation=1))  # to DME
        mine.send(controller_state(3, PUSH, 1))  # its page
        app.wait(r"DME: read: state 2, 2 codes")
        mine.send(controller_state(4, 0, 1))
        mine.send(controller_state(5, BACK, 1))
        mine.send(controller_state(6, 0, 1))  # a tap: back to the list, still running
        time.sleep(0.3)
        self.assertIsNone(app.proc.poll())
        mine.send(controller_state(7, BACK, 1))
        mine.send(controller_state(8, 0, 1))  # a tap on the list: out
        app.wait(r"BACK: closing", timeout=3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])

    def test_a_silent_engine_computer_asks_for_the_ignition(self):
        # Ignition off: the body controller answers through the head unit,
        # the engine computer and the others do not (car, 2026-11-30).
        self.car.codes = {0x40: [(0x801C10, 0x08), (0x801C11, 0x08)]}
        self.car.via = 2
        app = self.launch("show,diag,companion", {10: self.diag_app.fileno(), 11: self.page_fd})
        app.wait(r"diagnostics on, phone page")
        self.tap("read")
        self.wait_row("BDC (body): 801C10 stored, 801C11 stored")
        self.wait_page("The engine computer does not answer: is the ignition on?")
        self.assertIn("2 fault codes in 1 unit.", self.page())
        app.wait(r"BDC: read: state 2, 2 codes \(2 codes, MOST link\)")

    def test_units_after_a_silent_obd_request_wait_for_the_most_link(self):
        # Through the head unit's MOST link, the gearbox answers its codes but
        # not an OBD request; the link then refuses every unit a while.
        self.car.via = 2
        self.car.link_busy = 1.0
        app = self.launch("show,diag,companion", {10: self.diag_app.fileno(), 11: self.page_fd})
        app.wait(r"diagnostics on, phone page")
        self.tap("read")
        app.wait(r"EGS: no OBD answer: not asked again")
        app.wait(r"DSC: read: state 2, 1 codes \(1 code, MOST link\)")
        self.wait_row("DSC (stability): D35A20 pending")
        app.wait(r"BDC: read: state 3")
        self.tap("read")
        app.wait(r"DSC: read: state 2, 1 codes")
        app.wait(r"BDC: read: state 3")
        # The gearbox's OBD codes asked once.
        self.assertEqual([uds for ecu, uds in self.car.asked if ecu == 0x18 and len(uds) == 1], [b"\x03"])
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_no_gateway_is_said_once_read(self):
        self.car.route = False
        app = self.launch("show,diag,companion", {10: self.diag_app.fileno(), 11: self.page_fd})
        app.wait(r"diagnostics on, phone page")
        self.tap("read")
        self.wait_page("No gateway reached.")
        self.assertTrue(self.has_row("DME (engine): no gateway"), self.page())

    def test_codes_read_and_cleared_from_the_phone(self):
        env = {
            "NBT_LAUNCH": "user", "DISPLAY": self.display, "LIBGL_ALWAYS_SOFTWARE": "1",
            "NBT_NO_AUDIO": "1", "NBT_DATA_DIR": str(self.tmp),
            "NBT_BRIDGE_CAPS": "show,controller,diag,companion",
            "NBT_DIAG_FD": "10", "NBT_COMPANION_FD": "11", "NBT_COMPANION_EVENTS": str(self.events),
            "NBT_LANGUAGE": "en",
        }
        app = App(env, fixed={10: self.diag_app.fileno(), 11: self.page_fd})
        self.addCleanup(lambda: app.proc.poll() is None and app.proc.kill())
        app.wait(r"diagnostics on, phone page on")
        self.wait_page("Not read yet.")
        self.assertIn("button\tread\tRead all units\n", self.page())
        self.assertEqual(self.car.asked, [])  # nothing asked before a tap

        self.tap("read")
        self.wait_row("DME (engine): 120308 active, 2A2A00 stored, P0301 OBD, P1234 OBD, P0420 OBD")
        self.wait_row("DSC (stability): D35A20 pending")
        self.wait_page("3 fault codes in 2 units.")
        self.assertTrue(self.has_row("EGS (gearbox): no codes") and self.has_row("ACSM (airbags): no answer"))
        # Every unit a row the driver taps.
        self.assertIn("list\tunits\tTap a unit for its codes\t9\t0\tu0\tDME (engine): ", self.page())
        app.wait(r"HKFM: read: state 3")
        self.wait_row("HKFM (tailgate): no answer")
        allowed = {0x12, 0x13, 0x18, 0x19, 0x29, 0x01, 0x30, 0x40, 0x0D, 0x63}
        self.assertEqual({ecu for ecu, _ in self.car.asked}, allowed)
        # The head unit: its parts list only, once.
        self.assertEqual([uds for ecu, uds in self.car.asked if ecu == 0x63], [bytes([0x22, 0xf1, 0x01])])

        # The engine's own view: its codes, a row each.
        self.tap("units", "u0")
        self.wait_page("DME - engine")
        self.assertIn("list\tcodes\tTap a code for what it means\t5\t0\t", self.page())
        self.assertTrue(
            self.has_row("2A2A00 stored, Charging pressure actuator for VNT 2, activation: "
                         "Short circuit to B+"))
        # 120308: its title from the catalogue, and its warning light.
        self.assertTrue(self.has_row(
            "120308 active, Charging pressure control, plausibility Pressure too low, "
            "warning light on"))
        self.assertTrue(self.has_row("P0301 OBD stored, pending: Cylinder 1 Misfire Detected"))
        self.assertTrue(self.has_row("P1234 OBD pending: a code of the car's maker"))
        self.assertTrue(self.has_row("P0420 OBD permanent: Catalyst System Efficiency Below Threshold Bank 1"))
        self.assertIn("button\tclear0\tClear DME codes\n", self.page())
        # A window further down the list.
        self.tap("codes", "@3")
        self.wait_page("list\tcodes\tTap a code for what it means\t5\t3\tk2001234\t")

        # A BMW code's own view: what the unit keeps of it, and a web search.
        self.tap("codes", "k1120308")
        self.wait_page("title\tDME - 120308\n")
        app.wait(r"DME: 120308: seen 5, km 45120-46816, class 2, OBD 030100")
        self.wait_page("text\tSeen 5 times.\n")
        page = self.page()
        self.assertIn("text\tState: active.\n", page)
        self.assertIn("text\tCylinder 1 Misfire Detected (OBD P0301)\n", page)
        self.assertIn("text\tBMW: have it checked at the next stop.\n", page)
        self.assertIn("search\tSearch Google: BMW DME 120308\tBMW DME 120308\n", page)
        self.tap("unit")
        self.wait_page("title\tDME - engine\n")
        # An OBD code's: its likeliest causes; nothing asked of the unit.
        asked = len(self.car.asked)
        self.tap("codes", "k2000301")
        self.wait_page("title\tDME - P0301\n")
        page = self.page()
        self.assertIn("text\tLikely cause: Ignition coil of cylinder 1 faulty (coil, connector, ground)", page)
        self.assertIn("search\tSearch Google: BMW P0301\tBMW P0301\n", page)
        self.assertEqual(len(self.car.asked), asked)
        self.tap("unit")
        self.wait_page("title\tDME - engine\n")

        # A clear asks again; while the car moves the manager refuses it.
        self.tap("clear0")
        self.wait_page("Clear every fault code of DME (engine)?")
        self.assertIn("button\tyes\tClear them\n", self.page())
        self.car.moving = True
        self.tap("yes")
        self.wait_page("Stop the car, then clear.")
        self.car.moving = False
        self.tap("clear0")
        self.tap("yes")
        # The permanent OBD code stays after a clear.
        self.wait_page("1 OBD fault code: choose one for what it means.")
        self.tap("back")
        self.wait_row("DME (engine): P0420 OBD")
        self.wait_page("2 fault codes in 2 units.")
        # A code of BMW's network fault area says so.
        self.tap("units", "u4")
        self.wait_row("D35A20 pending, network fault")
        clears = [uds for ecu, uds in self.car.asked if uds[:1] == b"\x14"]
        self.assertEqual(len(clears), 2)
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_the_tailgate_module_is_read_and_cleared(self):
        """HKFM (0x0D), the tailgate module: read with the others, its own
        view, cleared like any unit (nf-diagnostics#1)."""
        self.car.codes[0x0D] = [(0x032A10, 0x09)]
        app = self.launch("show,diag,companion", {10: self.diag_app.fileno(), 11: self.page_fd})
        app.wait(r"diagnostics on, phone page on")
        self.tap("read")
        app.wait(r"HKFM: read: state 2, 1 codes")
        self.wait_row("HKFM (tailgate): 032A10 active")
        self.wait_page("4 fault codes in 3 units.")
        self.tap("units", "u8")
        self.wait_page("title\tHKFM - tailgate\n")
        self.assertIn("button\tclear8\tClear HKFM codes\n", self.page())
        self.tap("clear8")
        self.wait_page("Clear every fault code of HKFM (tailgate)?")
        self.tap("yes")
        app.wait(r"HKFM: clear: 14 FF .. -> status 0, answer 54")
        app.wait(r"HKFM: read: state 2, 0 codes")
        self.tap("back")
        self.wait_row("HKFM (tailgate): cleared, no codes")
        self.assertEqual([uds for ecu, uds in self.car.asked if ecu == 0x0D and uds[:1] == b"\x14"],
                         [b"\x14\xff\xff\xff"])
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_fault_still_there_comes_back_after_a_clear(self):
        env = {
            "NBT_LAUNCH": "user", "DISPLAY": self.display, "LIBGL_ALWAYS_SOFTWARE": "1",
            "NBT_NO_AUDIO": "1", "NBT_DATA_DIR": str(self.tmp),
            "NBT_BRIDGE_CAPS": "show,controller,diag,companion",
            "NBT_DIAG_FD": "10", "NBT_COMPANION_FD": "11", "NBT_COMPANION_EVENTS": str(self.events),
            "NBT_LANGUAGE": "en",
        }
        self.car.stuck.add(0x29)
        app = App(env, fixed={10: self.diag_app.fileno(), 11: self.page_fd})
        self.addCleanup(lambda: app.proc.poll() is None and app.proc.kill())
        app.wait(r"diagnostics on, phone page on")
        self.tap("read")
        self.wait_row("DSC (stability): D35A20 pending")
        self.tap("units", "u4")
        self.tap("clear4")
        self.wait_page("Clear every fault code of DSC (stability)?")
        self.tap("yes")
        # Taken, codes still there: once more in the extended session, then
        # the read says the faults came back.
        self.wait_page("Cleared, but they came back at once: these faults are still there.")
        asked = [uds.hex() for ecu, uds in self.car.asked if ecu == 0x29]
        start = asked.index("14ffffff")
        self.assertEqual(asked[start:start + 6],
                         ["14ffffff", "19020d", "1003", "14ffffff", "1001", "19020d"])
        app.wait(r"DSC: after the clear: D35A20 status 24")
        app.wait(r"DSC: clear: 14 FF .. -> status 0, answer 54")
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_closing_does_not_hang_on_a_silent_diag_channel(self):
        ours, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        ours.settimeout(5)
        self.addCleanup(ours.close)
        app = self.launch("show,controller,diag,companion", {10: theirs.fileno(), 11: self.page_fd})
        theirs.close()
        app.wait(r"diagnostics on, phone page on")
        self.tap("read")
        self.assertTrue(ours.recv(8192))
        started = time.monotonic()
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertLess(time.monotonic() - started, 1.0)
        self.assertNotIn(b"still busy while closing", app.buf)


class PackageTest(unittest.TestCase):
    def test_the_package_declares_its_bridge_and_settings(self):
        """The module, signed with a throw-away key: bridge 1.26, the
        diagnostics policy and the phone page, for NBT EVO and, from the same
        package.args, for the NBT."""
        if not (MGR_DIR / "tools/package.py").exists() or not VERIFY.exists():
            self.skipTest("the manager's tools/package.py or build/nbt-verify is missing")
        if not shutil.which("openssl"):
            self.skipTest("openssl is missing")
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            key, public = tmp / "app.key", tmp / "app.pub"
            subprocess.run(["openssl", "genrsa", "-out", key, "3072"], check=True, capture_output=True)
            subprocess.run(["openssl", "rsa", "-in", key, "-pubout", "-out", public], check=True,
                           capture_output=True)
            usage = subprocess.run([str(VERIFY)], capture_output=True, text=True).stderr
            for cpu in ("armle-v7", "x86"):
                with self.subTest(cpu=cpu):
                    if cpu == "x86" and "--platform" not in usage:
                        self.skipTest(f"{VERIFY} predates --platform: build it again")
                    self.check_package(tmp, key, public, cpu)

    def check_package(self, tmp, key, public, cpu):
        x86 = cpu == "x86"
        machine = 3 if x86 else 40  # EM_386, EM_ARM
        # A stand-in for the payload: an ELF header of the unit's CPU; with the
        # runner it carries the SDK's NBT ABI note, as the packer wants with `runner`.
        elf = bytearray(52)
        elf[:7] = b"\x7fELF\x01\x01\x01"
        if FORM == "native":
            struct.pack_into("<HH", elf, 16, 2, machine)
            binary, payload = tmp / f"stand-in-{cpu}", bytes(elf)
        else:
            note = struct.pack("<III", 4, 12, 1) + b"NBT\0" + struct.pack("<III", 1, 1, 1)
            struct.pack_into("<HHI", elf, 16, 3, machine, 1)
            struct.pack_into("<I", elf, 28, 52)
            struct.pack_into("<HHH", elf, 40, 52, 32, 1)
            phdr = struct.pack("<IIIIIIII", 4, 84, 0, 0, len(note), len(note), 4, 4)
            binary, payload = tmp / f"stand-in-{cpu}.so", bytes(elf) + phdr + note
        binary.write_bytes(payload)
        subprocess.run(["make", "-s", "-C", str(ROOT), "package", f"FORM={FORM}", f"BUILD_DIR={tmp}",
                        f"QNX_CPU={cpu}", f"PACKAGE_INPUT={binary}", f"APP_KEY={key}",
                        f"NBT_MGR_DIR={MGR_DIR}", f"NBT_SDK_DIR={SDK_DIR}", "APP_VERSION=0.1.0",
                        "APP_SEQ=1000"],
                       check=True, capture_output=True)
        package = tmp / ("diagnostics-0.1.0-x86.nbt" if x86 else "diagnostics-0.1.0.nbt")
        out = subprocess.run([str(VERIFY), *(["--platform", "qnx6.5-x86"] if x86 else []), str(package),
                              str(public), "diagnostics", "nbt_6.5_armv7"],
                             check=True, capture_output=True, text=True).stdout
        self.assertIn("app=diagnostics\n", out)
        self.assertIn("bridge=1.26\n", out)
        self.assertIn("bridge-uses=show,controller,runner\n", out)
        self.assertIn("bridge-optional=status,live-settings,diag,companion,touch,number-keys\n", out)
        self.assertIn("bridge-diag=01:codes+clear,0d:codes+clear,12:codes+clear,13:codes+clear,"
                      "18:codes+clear,19:codes+clear,29:codes+clear,30:codes+clear,40:codes+clear,"
                      "63:read\n", out)


class NoticeTest(unittest.TestCase):
    def test_the_notices_are_current(self):
        if not (SDK_DIR / "tools/third_party_notices.py").exists():
            self.skipTest("no SDK checkout for its notices")
        check = subprocess.run([sys.executable, str(ROOT / "tools/make_notice.py"), "--check"],
                               env=dict(os.environ, NBT_SDK_DIR=str(SDK_DIR)),
                               capture_output=True, text=True)
        if check.returncode and "no picolibc notices" in check.stderr:
            self.skipTest("no NBT toolchain for its notices")
        self.assertEqual(check.returncode, 0, check.stderr)


if __name__ == "__main__":
    unittest.main()
