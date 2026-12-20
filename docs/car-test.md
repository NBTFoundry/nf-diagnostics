<!-- SPDX-License-Identifier: MPL-2.0 -->
# Car test: Diagnostics

Packages: `diagnostics-0.0.1.nbt` (install), `diagnostics-0.0.2.nbt`
(update), `diagnostics-0.0.1-SHA256SUMS.txt`; the NBT Manager test kit
dev142 or later (bridge 1.9: fault codes, clearing, the phone page; an
older manager disables it). Parked, ignition on, about 20 minutes, phone
only, nothing in the OBD port.

Main questions: which units answer through NBT Manager's diagnostics, and
do the codes match what the car has?

## A. Install

| # | Do | Look for |
| --- | --- | --- |
| A0 | Phone: Library › open `diagnostics-0.0.1.nbt` | **Project: NBTFoundry nf-diagnostics**, **Licence: MPL-2.0**; **Uses: engine data, phone screen**; **Can: clear fault codes (when parked)** |
| A1 | Phone: Car › install Diagnostics; approve on the car | The review shows the same Uses and Can lines; health check passes, "Installed" |
| A2 | Car: hold the push on **diagnostics** › settings | One setting: Debug log |

## B. Read on the car

| # | Do | Look for |
| --- | --- | --- |
| B1 | Start **diagnostics** | NBT Manager's look; "Not read yet.", "Read all units", then 9 rows (DME, DME2, EGS, VTG, DSC, ACSM, EPS, BDC, HKFM), each "not read", then "Units to read" |
| B2 | Push **Read all units**; wait up to a minute. **Take a photo** | Each row: "reading...", then "N codes", "no codes", "no answer" or "not reached". Expected silent: DME2 (except V8/V12), VTG (except xDrive), HKFM (except a power tailgate). The first line names the way ("Read through the head unit." or "the car's gateway."). "The engine computer does not answer: is the ignition on?": switch it on and read again. A row saying "no gateway" or "gateway busy": note which |
| B3 | Turn to a unit with codes, push | Its codes: six hex digits, then active (red), stored or pending (amber). **Take a photo**. If you know the car's codes (a workshop report, another reader), do they match? |
| B4 | **Read again** | The same list |
| B5 | BACK | Back on the list, on that unit |
| B5b | A tap on a row, a drag up and down, a swipe to the right on a unit's page | The row opens, the focus moves, the list comes back |
| B5c | **Units to read**: turn DME2 off, BACK, push **Read 8 of 9 units**; close and start again | DME2 "off", then left "not read"; after the start still "Read 8 of 9 units". Turn DME2 on again |
| B6 | App Manager (MENU) | The row's status: "N fault codes" (or "No fault codes") |

## C. On the phone

| # | Do | Look for |
| --- | --- | --- |
| C1 | Phone: Car › diagnostics › **Phone page** | "N fault codes in M units", one line per unit with its codes, a **Clear X codes** button under each unit with codes |
| C2 | **Read all units** on the phone | Within a minute the page and the car's list both show the results again |

## D. Clearing (optional: it erases what a workshop may want to see)

Pick a unit whose codes you do not need, e.g. an old stored code.

| # | Do | Look for |
| --- | --- | --- |
| D1 | Car: open the unit › **Clear codes** | "Clear every fault code of …? Only while the car stands still." **No** is selected |
| D2 | Push on **No** | Back on the unit, nothing cleared |
| D3 | **Clear codes** › **Yes, clear them** | "clearing...", then "cleared, no codes", or fewer codes (an active fault comes back at once) |
| D4 | Phone: **Clear X codes** for another unit with codes, then **Keep them** | Nothing cleared |
| D5 | Same, then **Clear them** | Its line says "cleared, no codes" (or fewer codes); the car's list too |

## E. Update and close

| # | Do | Look for |
| --- | --- | --- |
| E1 | Phone: update to `diagnostics-0.0.2.nbt`; approve | Health check passes; the list starts "not read" again |
| E2 | Car: BACK on the list | Diagnostics closes at once (a long hold closes it from any page) |

To go back: phone › diagnostics › Uninstall, confirmed on the car.

## What to send back

- The results, one line per step (OK, or what you saw).
- Photos: the list (B2), a unit's codes (B3).
- Before switching off: phone › **diagnostics** › **Show log** › Share (the
  lines `DME: read: state 2, N codes (N codes, MOST link)`; state 3 is no
  answer, 4 a negative answer, 5 no gateway or not reached, 6 gateway busy).
  If the engine computer stayed silent with the ignition on: Car › Manage ›
  **Manager log** after the read, too.
