// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_SCANNER_HPP
#define NF_DIAGNOSTICS_SCANNER_HPP

#include <pthread.h>
#include <stdint.h>

#include "nbt/app/completion.hpp"
#include "nbt/app/diag.hpp"
#include "units.hpp"

namespace diagnostics {

/* Reads and clears fault codes through NBT Manager's diagnostics (capability
 * `diag`) on a thread of its own: each request waits for the car. One job
 * at a time, in the order asked; asking for what is already queued adds
 * nothing. */
class Scanner {
 public:
  Scanner();
  ~Scanner();
  /* False without the capability (and then every job is ignored). */
  bool start();
  /* Stops the thread, waiting up to `wait_ms` (0: until joined). Returns
   * true when the thread has joined. */
  bool stop(unsigned wait_ms = 0);
  bool available() const { return running_; }

  /* Reads the units `chosen` turns on (a bit each, bit i for kUnits[i]). */
  void read_all(unsigned chosen);
  void read(unsigned unit);
  /* Clears every code of `unit`, then reads it again. */
  void clear(unsigned unit);
  /* Asks `unit` what it keeps of code `dtc` (19 06 and 19 04: how often,
   * at which mileage, its OBD code); the answers are logged too. */
  void details(unsigned unit, uint32_t dtc);

  /* The results and the last code's details; the returned number grows with
   * every change. */
  uint64_t snapshot(UnitResult out[kUnitCount], CodeDetails* details = NULL);
  bool busy();

 private:
  enum Kind { kRead, kClear, kDetails };
  struct Job {
    Kind kind;
    unsigned unit;
    bool after_clear;  // a read that shows what a clear left
    uint32_t dtc;      // kDetails
  };
  enum { kQueue = 2 * kUnitCount };

  Scanner(const Scanner&);
  Scanner& operator=(const Scanner&);
  static void* thread_main(void* self);
  void loop();
  bool quitting();
  void push(Kind kind, unsigned unit, bool after_clear = false, uint32_t dtc = 0);
  void run(const Job& job);
  /* The OBD codes of unit `index` into `result`: stored, pending, permanent. */
  void read_obd(unsigned index, UnitResult* result);
  void read_details(unsigned unit, uint32_t dtc);
  /* Clears unit `index`'s codes into `result`: 14 FF FF FF, again in the
   * unit's extended session when it refuses or keeps codes. */
  void clear_unit(unsigned index, UnitResult* result);
  /* 14 FF FF FF to `unit`, between 10 03 and 10 01 when `extended`; every
   * answer logged as it came. kOk with *nrc 0 when the unit took it. */
  nbt::app::Diag::Status send_clear(const Unit& unit, bool extended, uint8_t* nrc);
  /* The faults `unit` still holds (logged with their status); -1 unread. */
  long codes_left(const Unit& unit);
  /* 19 <report> <dtc> <record> into `answer` (logged); false without an answer. */
  bool ask_details(const Unit& unit, uint32_t dtc, uint8_t report, uint8_t record, uint8_t* answer,
                   size_t capacity, size_t* size);
  void set(unsigned unit, const UnitResult& result);
  /* Once a run: the head unit's own parts list (0x63, 22 F101), logged as it
   * came for the compatibility tables. Not shown: what it says is not known
   * well enough yet. */
  void log_head_unit();

  nbt::app::Diag diag_;
  pthread_t thread_;
  nbt::app::Completion* finished_;
  pthread_mutex_t mutex_;
  pthread_cond_t wake_;
  bool running_, quit_, working_;
  bool obd_refused_;
  bool head_unit_logged_;  // this NBT Manager does not allow OBD codes (before bridge 1.13)
  unsigned obd_silent_;    // units whose OBD request got no answer in time, a bit each
  uint64_t settle_until_;  // until then, a unit not reached through MOST is asked again
  Job queue_[kQueue];
  unsigned head_, count_;
  UnitResult results_[kUnitCount];
  CodeDetails details_;
  uint64_t version_;
};

}  // namespace diagnostics

#endif
