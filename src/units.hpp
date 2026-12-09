// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_UNITS_HPP
#define NF_DIAGNOSTICS_UNITS_HPP

#include <stddef.h>
#include <stdint.h>

#include "obd.hpp"
#include "text.hpp"

namespace diagnostics {

/* The control units it reads: their diagnostic address, short name and
 * what they do; `obd`: it also reports OBD codes (engine and gearbox).
 * release/package.args lists the same addresses. */
struct Unit {
  uint8_t address;
  const char* name;
  TextId role;
  bool obd;
};
enum { kUnitCount = 8, kCodesMax = 48, kObdMax = 16 };
extern const Unit kUnits[kUnitCount];

/* One fault code: its three bytes and its UDS status byte. */
struct Code {
  uint32_t dtc;
  uint8_t status;
};

/* What is known of one unit. */
struct UnitResult {
  enum State {
    kNotRead,
    kReading,
    kRead,      // codes[0..count) of total
    kNoAnswer,  // no answer in time: often a unit this car does not have
    kRefused,   // the unit answered with a negative code (nrc)
    kNoRoute,   // no gateway reached; with `most`, the head unit's link does not reach it
    kBusy,      // another tester holds the gateway
    kClearing,
    kNotParked,  // a clear while the car moves
    kFailed,     // anything else (the manager went away, a malformed answer)
  };
  State state;
  uint8_t nrc;
  bool most;     // the answer, or its lack, came through the head unit's MOST link
  bool cleared;  // the last clear went through (the read after it shows what is left)
  size_t count, total;
  Code codes[kCodesMax];
  // The OBD codes the unit gave too (bridge 1.13 on: none from an older NBT Manager).
  size_t obd_count;
  ObdCode obd_codes[kObdMax];
};

/* The status bits a read asks for and keeps: test failed, pending, confirmed
 * (ISO 14229-1). Every bit (0xFF) lists each code a unit knows, more than
 * the head unit's MOST link carries back. */
enum { kFaultMask = 0x0D };

/* The faults among the codes Diag::codes gives (4 bytes each: the code, its
 * status) whose status says test failed, pending or confirmed; at most
 * `max` kept, `*total` counts them all. */
size_t parse_codes(const uint8_t* data, size_t size, Code* out, size_t max, size_t* total);
/* "120308": the code as BMW's tools print it. */
void format_code(uint32_t dtc, char out[7]);
/* "active" (failing now), "pending" or "stored". */
const char* code_state(uint8_t status);
/* A code of BMW's network fault area (0xC90000-0xEFFFFF in every unit): a
 * signal or message from another unit missing or invalid, a bus off. */
bool network_code(uint32_t dtc);
/* The kind of fault a code of `unit` reports, from how BMW numbers them:
 * "fuel system", "valve timing (VANOS, Valvetronic, camshafts)"... or NULL.
 * The network area for every unit, 0x02xxxx (the unit itself) for every
 * unit, and the engine computers' ranges; the other units keep their codes
 * in one mixed range. */
const char* code_category(const Unit& unit, uint32_t dtc);
/* What a code adds to its state: its kind ("network fault", "fuel system"),
 * "warning light on", "failed this drive", "" when nothing. */
void code_note(const Unit& unit, const Code& code, char* out, size_t size);
/* A short summary: "3 codes", "no codes", "not read", "reading...". */
void summary(const UnitResult& result, char* out, size_t size);
/* The car as a whole: "3 fault codes in 2 units.", "No fault codes.", "No
 * gateway reached.", "No unit answered.", "Not read yet." */
void overall(const UnitResult* results, bool busy, char* out, size_t size);
/* The same for NBT Manager's status line, in English: at most 24 printable
 * ASCII characters ("3 fault codes", "Reading..."), not a catalog text. */
void status_line(const UnitResult* results, bool busy, char* out, size_t size);
/* What the driver can do about it, or which way the answers came; "" when
 * there is nothing to say: "The engine computer does not answer: is the
 * ignition on?", "Read through the head unit." */
void advice(const UnitResult* results, char* out, size_t size);
/* One unit's state in a sentence: "2 fault codes.", "No answer: this car may
 * not have it, or the ignition is off." */
void explain(const UnitResult& result, char* out, size_t size);
/* "DME (engine): 120308 active, 2A2A00 stored, P0301 OBD", cut to `size`
 * with "...". */
void unit_line(const Unit& unit, const UnitResult& result, char* out, size_t size);

/* The rows under a unit's actions: its codes, a row "and 3 more" when it has
 * more than it keeps, then its OBD codes. */
enum CodeRow { kNoRow, kCodeRow, kMoreRow, kObdRow };
int code_rows(const UnitResult& result);
/* What row `row` (0 = the first code) is; `*index` into codes or obd_codes. */
CodeRow code_row(const UnitResult& result, int row, size_t* index);
/* What tells a row apart across reads: the code and its kind; 0 for none. */
uint32_t code_key(const UnitResult& result, int row);

/* What a unit keeps of one of its own codes (19 06 extended data, 19 04
 * snapshots), in the layout BMW's units share: extended data records 01 (a
 * condition byte), 02 (how often it occurred, stopping at 255), 03 (a
 * healing counter), 91 and 93 (OBD); snapshot identifiers 1700 (mileage, 3
 * bytes, km), 1701 (time, 4), 1702 (its OBD code, 3), 1731 (fault class, 1),
 * 1750 (1), 1751 (3), 1768 (4), 1769 (6), each record's own ones after them.
 * -1: not given. */
struct CodeDetails {
  enum State { kNone, kReading, kRead, kFailed };
  State state;
  unsigned unit;
  uint32_t dtc;
  int occurrences, healing, fault_class;
  long km_first, km_last;  // the lowest and highest mileage of its snapshots
  uint32_t sae;            // 1702 as given (0: none)
};
void clear_details(CodeDetails* details);
/* 59 06 <code> <status> then records; false when it is not that code's. */
bool parse_extended(const uint8_t* answer, size_t size, CodeDetails* details);
/* 59 04 <code> <status> then records (number, identifier count, then each
 * identifier and its value); false when it is not that code's. `*complete`:
 * every record was read (an identifier of the unit's own stops the reading,
 * since only it knows its length). */
bool parse_snapshot(const uint8_t* answer, size_t size, CodeDetails* details, bool* complete);
/* The OBD code in a snapshot's 1702, or 0. */
uint16_t sae_code(uint32_t value);

/* A code's own page: its title ("DME - 120308"), state, a line saying what it
 * is, then what the unit keeps of it (`details`, when about this code), what
 * its status bits and, for an OBD code, its likeliest causes say, a row each. */
enum { kPageLines = 16, kLineMax = 120 };
struct CodePage {
  char title[48];
  char state[40];
  char info[512];
  int lines;
  char line[kPageLines][kLineMax];
};
/* False when there is no code at `row`. */
bool code_page(const Unit& unit, const UnitResult& result, int row, const CodeDetails* details,
               CodePage* out);
/* What to search the web for about row `row`: "BMW DME 120308", "BMW P0301";
 * false (and "") for a row without a code. */
bool code_search(const Unit& unit, const UnitResult& result, int row, char* out, size_t size);
/* A code in one line, for the phone: "120308 active, warning light on" or
 * "P0301 OBD stored: Cylinder 1 Misfire Detected"; `causes` the OBD code's
 * likeliest causes ("Likely: ...; ..."), "" when none. */
void code_text(const Unit& unit, const UnitResult& result, int row, char* out, size_t size,
               char* causes, size_t causes_size);

}  // namespace diagnostics

#endif
