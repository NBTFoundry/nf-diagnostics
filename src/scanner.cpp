// SPDX-License-Identifier: MPL-2.0
#include "scanner.hpp"

#include <new>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "nbt/app/clock.hpp"
#include "nbt/app/log.hpp"

namespace diagnostics {

namespace {

UnitResult::State state_of(nbt::app::Diag::Status status) {
  switch (status) {
    case nbt::app::Diag::kTimeout:
      return UnitResult::kNoAnswer;
    case nbt::app::Diag::kRefused:
      return UnitResult::kRefused;
    case nbt::app::Diag::kNoRoute:
      return UnitResult::kNoRoute;
    case nbt::app::Diag::kBusy:
      return UnitResult::kBusy;
    case nbt::app::Diag::kNotParked:
      return UnitResult::kNotParked;
    default:
      return UnitResult::kFailed;
  }
}

// An OBD request: the engine answers at once or not at all.
const unsigned kObdTimeoutMs = 1500;
// After a request the head unit's MOST link gave up on, it waits longer than
// we did and refuses every other unit as busy until then (car, 1 Dec: a
// gearbox's OBD request, then five units "not reached" within 0.2 s). A unit
// not reached in that time is asked again until it ends.
const uint64_t kLinkSettleMs = 6000;
const unsigned kLinkRetryUs = 250 * 1000;

}  // namespace

Scanner::Scanner()
    : thread_(),
      finished_(NULL),
      running_(false),
      quit_(false),
      working_(false),
      obd_refused_(false),
      head_unit_logged_(false),
      obd_silent_(0),
      settle_until_(0),
      queue_(),
      head_(0),
      count_(0),
      version_(0) {
  pthread_mutex_init(&mutex_, NULL);
  pthread_cond_init(&wake_, NULL);
  memset(results_, 0, sizeof(results_));
  clear_details(&details_);
}

Scanner::~Scanner() {
  stop();
  pthread_cond_destroy(&wake_);
  pthread_mutex_destroy(&mutex_);
}

bool Scanner::start() {
  if (running_ || !diag_.init()) return false;
  finished_ = new (std::nothrow) nbt::app::Completion;
  if (!finished_ || !finished_->valid()) {
    delete finished_;
    finished_ = NULL;
    return false;
  }
  quit_ = false;
  if (pthread_create(&thread_, NULL, &Scanner::thread_main, this)) {
    delete finished_;
    finished_ = NULL;
    return false;
  }
  running_ = true;
  return true;
}

bool Scanner::stop(unsigned wait_ms) {
  if (!running_) return true;
  pthread_mutex_lock(&mutex_);
  quit_ = true;
  pthread_cond_broadcast(&wake_);
  pthread_mutex_unlock(&mutex_);
  diag_.cancel();
  if (wait_ms > 0 && finished_->wait(wait_ms) != nbt::app::Completion::kCompleted) {
    return false; // The worker still owns its state, including finished_.
  }
  pthread_join(thread_, NULL);
  running_ = false;
  delete finished_;
  finished_ = NULL;
  return true;
}

void* Scanner::thread_main(void* self) {
  Scanner* worker = static_cast<Scanner*>(self);
  worker->loop();
  worker->finished_->complete();
  return NULL;
}

void Scanner::push(Kind kind, unsigned unit, bool after_clear, uint32_t dtc) {
  if (!running_ || unit >= kUnitCount) return;
  pthread_mutex_lock(&mutex_);
  bool queued = false;
  for (unsigned i = 0; i < count_; ++i) {
    const Job& job = queue_[(head_ + i) % kQueue];
    queued = queued || (job.kind == kind && job.unit == unit && job.after_clear == after_clear &&
                        job.dtc == dtc);
  }
  if (!queued && count_ < kQueue) {
    queue_[(head_ + count_++) % kQueue] = Job{kind, unit, after_clear, dtc};
    if (kind != kDetails) {  // the screen shows the unit busy
      results_[unit].state = kind == kRead ? UnitResult::kReading : UnitResult::kClearing;
      ++version_;
    }
    pthread_cond_signal(&wake_);
  }
  pthread_mutex_unlock(&mutex_);
}

void Scanner::read_all(unsigned chosen) {
  for (unsigned i = 0; i < kUnitCount; ++i) {
    if (chosen & (1u << i)) push(kRead, i);
  }
}

void Scanner::read(unsigned unit) {
  push(kRead, unit);
}

void Scanner::clear(unsigned unit) {
  push(kClear, unit);
  push(kRead, unit, true);
}

void Scanner::details(unsigned unit, uint32_t dtc) {
  if (!running_ || unit >= kUnitCount) return;
  pthread_mutex_lock(&mutex_);
  clear_details(&details_);
  details_.state = CodeDetails::kReading;
  details_.unit = unit;
  details_.dtc = dtc & 0xFFFFFFu;
  ++version_;
  pthread_mutex_unlock(&mutex_);
  push(kDetails, unit, false, dtc & 0xFFFFFFu);
}

bool Scanner::quitting() {
  pthread_mutex_lock(&mutex_);
  const bool quit = quit_;
  pthread_mutex_unlock(&mutex_);
  return quit;
}

void Scanner::loop() {
  pthread_mutex_lock(&mutex_);
  while (!quit_) {
    if (!count_) {
      pthread_cond_wait(&wake_, &mutex_);
      continue;
    }
    const Job job = queue_[head_];
    head_ = (head_ + 1) % kQueue;
    --count_;
    working_ = true;
    pthread_mutex_unlock(&mutex_);
    run(job);
    pthread_mutex_lock(&mutex_);
    working_ = false;
  }
  pthread_mutex_unlock(&mutex_);
}

void Scanner::log_head_unit() {
  head_unit_logged_ = true;
  uint8_t answer[512];
  size_t size = 0;
  uint8_t nrc = 0;
  const nbt::app::Diag::Status status =
      diag_.read(0x63, 0xf101, answer, sizeof(answer), &size, &nrc);
  nbt::app::log_info("head unit: 22 F101: status %d, nrc %02X, %u bytes (%s)",
                     static_cast<int>(status), nrc, static_cast<unsigned>(size),
                     diag_.last_via() == nbt::app::Diag::kViaMost ? "MOST" : "gateway");
  for (size_t at = 0; status == nbt::app::Diag::kOk && at < size; at += 64) {
    char hex[2 * 64 + 1];
    const size_t n = size - at < 64 ? size - at : 64;
    for (size_t i = 0; i < n; ++i) snprintf(hex + 2 * i, 3, "%02X", answer[at + i]);
    nbt::app::log_info("head unit: F101 +%u: %s", static_cast<unsigned>(at), hex);
  }
}

void Scanner::run(const Job& job) {
  if (!head_unit_logged_) log_head_unit();
  const Unit& unit = kUnits[job.unit];
  if (job.kind == kDetails) {
    read_details(job.unit, job.dtc);
    return;
  }
  UnitResult result;
  memset(&result, 0, sizeof(result));
  if (job.kind == kClear) {
    clear_unit(job.unit, &result);
    if (!result.cleared) {
      // The read queued after it would hide why: drop it.
      pthread_mutex_lock(&mutex_);
      if (count_ && queue_[head_].kind == kRead && queue_[head_].unit == job.unit) {
        head_ = (head_ + 1) % kQueue;
        --count_;
      }
      pthread_mutex_unlock(&mutex_);
    }
    set(job.unit, result);
    return;
  }
  uint8_t answer[4 * 255 + 1];
  size_t size = 0;
  nbt::app::Diag::Status status;
  for (;;) {
    status = diag_.codes(unit.address, kFaultMask, answer, sizeof(answer), &size, &result.nrc);
    if (status != nbt::app::Diag::kNoRoute || diag_.last_via() != nbt::app::Diag::kViaMost ||
        nbt::app::monotonic_ms() >= settle_until_ || quitting()) {
      break;
    }
    usleep(kLinkRetryUs);  // the MOST link still waits for an earlier answer
  }
  if (quitting()) return;
  result.most = diag_.last_via() == nbt::app::Diag::kViaMost;
  if (status != nbt::app::Diag::kOk) {
    result.state = state_of(status);
  } else if (result.nrc) {
    result.state = UnitResult::kRefused;
  } else {
    result.state = UnitResult::kRead;
    result.count = parse_codes(answer, size, result.codes, kCodesMax, &result.total);
    if (unit.obd && !obd_refused_ && !(obd_silent_ & 1u << job.unit)) read_obd(job.unit, &result);
  }
  result.cleared = job.after_clear;
  char text[32];
  summary(result, text, sizeof(text));
  nbt::app::log_info("%s: read: state %d, %u codes (%s, %s)", unit.name,
                     static_cast<int>(result.state), static_cast<unsigned>(result.total), text,
                     result.most ? "MOST link" : "gateway");
  set(job.unit, result);
}

void Scanner::clear_unit(unsigned index, UnitResult* result) {
  const Unit& unit = kUnits[index];
  nbt::app::Diag::Status status = send_clear(unit, false, &result->nrc);
  // Refused, or taken while the codes stay: once more as a workshop tester
  // does, in the unit's extended session. A fault still there comes back
  // either way; the read queued after this one shows it.
  const long left = status == nbt::app::Diag::kOk && !result->nrc ? codes_left(unit) : 0;
  if (status == nbt::app::Diag::kOk && (result->nrc || left > 0) && !quitting()) {
    uint8_t nrc = 0;
    const nbt::app::Diag::Status again = send_clear(unit, true, &nrc);
    if (again == nbt::app::Diag::kOk && (!nrc || result->nrc)) {
      status = again;
      result->nrc = nrc;
    }
  }
  result->state = status != nbt::app::Diag::kOk ? state_of(status)
                  : result->nrc                 ? UnitResult::kRefused
                                                : UnitResult::kReading;
  result->cleared = status == nbt::app::Diag::kOk && !result->nrc;
  result->most = diag_.last_via() == nbt::app::Diag::kViaMost;
  nbt::app::log_info("%s: clear: %s (nrc %02X, %s)", unit.name,
                     result->cleared ? "done" : "not done", result->nrc,
                     result->most ? "MOST link" : "gateway");
}

nbt::app::Diag::Status Scanner::send_clear(const Unit& unit, bool extended, uint8_t* nrc) {
  static const uint8_t kExtended[] = {0x10, 0x03}, kDefault[] = {0x10, 0x01};
  static const uint8_t kClearAll[] = {0x14, 0xFF, 0xFF, 0xFF};
  const struct {
    const uint8_t* uds;
    size_t size;
    unsigned timeout_ms;
  } steps[] = {{kExtended, 2, 2000}, {kClearAll, 4, 5000}, {kDefault, 2, 2000}};
  *nrc = 0;
  nbt::app::Diag::Status result = nbt::app::Diag::kOk;
  for (size_t i = extended ? 0 : 1; i < (extended ? 3u : 2u); ++i) {
    uint8_t answer[16];
    size_t size = 0;
    const nbt::app::Diag::Status status =
        diag_.request(unit.address, steps[i].uds, steps[i].size, answer, sizeof(answer), &size,
                      steps[i].timeout_ms);
    char hex[3 * sizeof(answer) + 1] = "";
    for (size_t b = 0; b < size && b < sizeof(answer); ++b) {
      snprintf(hex + 3 * b, sizeof(hex) - 3 * b, "%02X ", answer[b]);
    }
    nbt::app::log_info("%s: clear: %02X %02X%s -> status %d, answer %s", unit.name,
                       steps[i].uds[0], steps[i].uds[1], steps[i].size > 2 ? " .." : "",
                       static_cast<int>(status), size ? hex : "none");
    if (i == 2) break;  // back to the default session: its answer changes nothing
    if (status != nbt::app::Diag::kOk) return status;
    if (size >= 3 && answer[0] == 0x7F) {
      *nrc = answer[2];
      if (i == 0) return nbt::app::Diag::kOk;  // no extended session: no clear in it
    } else if (!size || answer[0] != steps[i].uds[0] + 0x40) {
      result = nbt::app::Diag::kMalformed;
    }
  }
  return result;
}

long Scanner::codes_left(const Unit& unit) {
  uint8_t answer[4 * 255 + 1];
  size_t size = 0;
  uint8_t nrc = 0;
  if (diag_.codes(unit.address, kFaultMask, answer, sizeof(answer), &size, &nrc) !=
          nbt::app::Diag::kOk ||
      nrc) {
    return -1;
  }
  for (size_t i = 0; i + 4 <= size && i < 4 * 8; i += 4) {
    nbt::app::log_info("%s: after the clear: %02X%02X%02X status %02X", unit.name, answer[i],
                       answer[i + 1], answer[i + 2], answer[i + 3]);
  }
  return static_cast<long>(size / 4);
}

void Scanner::read_obd(unsigned index, UnitResult* result) {
  const Unit& unit = kUnits[index];
  static const ObdKind kKinds[] = {kObdStored, kObdPending, kObdPermanent};
  for (unsigned k = 0; k < sizeof(kKinds) / sizeof(kKinds[0]); ++k) {
    if (quitting()) return;
    const uint8_t service = obd_service(kKinds[k]);
    uint8_t answer[256];
    size_t size = 0;
    const nbt::app::Diag::Status status =
        diag_.request(unit.address, &service, 1, answer, sizeof(answer), &size, kObdTimeoutMs);
    if (status == nbt::app::Diag::kRefused) {
      obd_refused_ = true;
      nbt::app::log_info("OBD codes: this NBT Manager does not allow them (bridge 1.13)");
      return;
    }
    const bool ok =
        status == nbt::app::Diag::kOk &&
        parse_obd(service, answer, size, kKinds[k], result->obd_codes, &result->obd_count, kObdMax);
    if (!ok) {
      nbt::app::log_info("%s: OBD %02X: status %d, answer %02X %02X", unit.name, service,
                         static_cast<int>(status), size ? answer[0] : 0, size > 2 ? answer[2] : 0);
      // A unit without OBD answers none of them. One that answered its own
      // codes but not this, not even in time, is not asked again: through
      // the MOST link, its request keeps the link busy a while.
      if (status == nbt::app::Diag::kTimeout) {
        obd_silent_ |= 1u << index;
        if (diag_.last_via() == nbt::app::Diag::kViaMost) {
          settle_until_ = nbt::app::monotonic_ms() + kLinkSettleMs;
        }
        nbt::app::log_info("%s: no OBD answer: not asked again", unit.name);
      }
      if (kKinds[k] == kObdStored) return;
    }
  }
  nbt::app::log_info("%s: OBD: %u codes", unit.name, static_cast<unsigned>(result->obd_count));
}

bool Scanner::ask_details(const Unit& unit, uint32_t dtc, uint8_t report, uint8_t record,
                          uint8_t* answer, size_t capacity, size_t* size) {
  const uint8_t uds[6] = {0x19,
                          report,
                          static_cast<uint8_t>(dtc >> 16),
                          static_cast<uint8_t>(dtc >> 8),
                          static_cast<uint8_t>(dtc),
                          record};
  *size = 0;
  const nbt::app::Diag::Status status =
      diag_.request(unit.address, uds, sizeof(uds), answer, capacity, size, 3000);
  nbt::app::log_info("%s: %06X 19 %02X %02X: status %d, %u bytes", unit.name,
                     static_cast<unsigned>(dtc), report, record, static_cast<int>(status),
                     static_cast<unsigned>(*size));
  for (size_t at = 0; status == nbt::app::Diag::kOk && at < *size; at += 64) {
    char hex[2 * 64 + 1];
    const size_t n = *size - at < 64 ? *size - at : 64;
    for (size_t i = 0; i < n; ++i) snprintf(hex + 2 * i, 3, "%02X", answer[at + i]);
    nbt::app::log_info("%s: %06X 19 %02X +%u: %s", unit.name, static_cast<unsigned>(dtc), report,
                       static_cast<unsigned>(at), hex);
  }
  return status == nbt::app::Diag::kOk && *size;
}

void Scanner::read_details(unsigned index, uint32_t dtc) {
  const Unit& unit = kUnits[index];
  CodeDetails details;
  clear_details(&details);
  details.unit = index;
  details.dtc = dtc;
  uint8_t answer[1024];
  size_t size = 0;
  bool any = false;
  // How often (extended data), then the conditions when it set (snapshots).
  if (ask_details(unit, dtc, 0x06, 0xFF, answer, sizeof(answer), &size)) {
    any = parse_extended(answer, size, &details) || any;
  }
  if (quitting()) return;
  bool complete = false;
  if (ask_details(unit, dtc, 0x04, 0xFF, answer, sizeof(answer), &size)) {
    any = parse_snapshot(answer, size, &details, &complete) || any;
  }
  // An identifier of the unit's own hides the records after it: each record
  // alone then, until the unit has no more.
  for (uint8_t record = 1; any && !complete && record <= 8; ++record) {
    if (quitting()) return;
    bool whole = false;
    if (!ask_details(unit, dtc, 0x04, record, answer, sizeof(answer), &size) ||
        !parse_snapshot(answer, size, &details, &whole)) {
      break;
    }
  }
  details.state = any ? CodeDetails::kRead : CodeDetails::kFailed;
  nbt::app::log_info("%s: %06X: seen %d, km %ld-%ld, class %d, OBD %06X", unit.name,
                     static_cast<unsigned>(dtc), details.occurrences, details.km_first,
                     details.km_last, details.fault_class, static_cast<unsigned>(details.sae));
  pthread_mutex_lock(&mutex_);
  if (details_.unit == index && details_.dtc == dtc) {  // still the code asked for
    details_ = details;
    ++version_;
  }
  pthread_mutex_unlock(&mutex_);
}

void Scanner::set(unsigned unit, const UnitResult& result) {
  pthread_mutex_lock(&mutex_);
  // A job still queued for it keeps its state on screen.
  UnitResult::State queued = result.state;
  for (unsigned i = 0; i < count_; ++i) {
    const Job& job = queue_[(head_ + i) % kQueue];
    if (job.unit == unit) queued = job.kind == kRead ? UnitResult::kReading : UnitResult::kClearing;
  }
  results_[unit] = result;
  if (queued != result.state && result.state != UnitResult::kNotParked &&
      result.state != UnitResult::kRefused) {
    results_[unit].state = queued;
  }
  ++version_;
  pthread_mutex_unlock(&mutex_);
}

uint64_t Scanner::snapshot(UnitResult out[kUnitCount], CodeDetails* details) {
  pthread_mutex_lock(&mutex_);
  memcpy(out, results_, sizeof(results_));
  if (details) *details = details_;
  const uint64_t version = version_;
  pthread_mutex_unlock(&mutex_);
  return version;
}

bool Scanner::busy() {
  pthread_mutex_lock(&mutex_);
  const bool busy = working_ || count_;
  pthread_mutex_unlock(&mutex_);
  return busy;
}

}  // namespace diagnostics
