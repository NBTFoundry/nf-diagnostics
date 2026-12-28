<!-- SPDX-License-Identifier: MPL-2.0 -->
<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/logo-dark.svg">
    <img src="docs/assets/logo-light.svg" alt="NBTFoundry" height="44">
  </picture>
</p>

<h1 align="center">Diagnostics for NBT Manager</h1>

> **Warning: installing or modifying this software can brick your head unit. Recovery may require professional service or replacement, at your expense. Provided AS IS; use at your own risk, subject to applicable law.** [Read the risk and liability disclaimer](DISCLAIMER.md).

<p align="center"><img src="docs/diagnostics.png" alt="Diagnostics on the iDrive screen: Read all units, then eight control units with their fault codes" width="720"></p>

The fault codes of the car's main control units, read and cleared on the
iDrive screen or in the NBT Manager phone app. The screen follows NBT
Manager's look (BMW, MINI or Supra), drawn by the SDK's UI kit. Runs on the
[NBT App SDK](https://github.com/NBTFoundry/sdk), installed through
[NBT Manager](https://github.com/NBTFoundry/manager), which sends every
request to the car and refuses anything else.

**Supported head units:** BMW NBT EVO (iDrive 6), and the NBT (its own
package, `diagnostics-<version>-x86.nbt`; [below](#the-nbt)). The [EntryNav2](https://nbtfoundry.github.io/compatibility.html#entrynav2)
(beta) takes the same package as NBT EVO.

Not affiliated with or endorsed by BMW AG. BMW, iDrive and NBT are trademarks
of BMW AG.

## Touch screen

Tap a row to open a unit or choose an action; drag up or down to move through a long list. Clearing codes takes a second tap, on the question. Swipe right to go back, and out of the application from the list. This package requires bridge 1.20 (NBT Manager 0.26.0 or later).

## What it reads

| Unit | Address | Role |
| --- | --- | --- |
| DME | 0x12 | engine |
| DME2 | 0x13 | second engine computer (V8, V12) |
| EGS | 0x18 | gearbox |
| VTG | 0x19 | transfer case (xDrive) |
| DSC | 0x29 | stability control |
| ACSM | 0x01 | airbags |
| EPS | 0x30 | steering |
| BDC | 0x40 | body (FEM or BDC) |
| HKFM | 0x0D | tailgate (cars with a power tailgate) |

- **Codes:** six hex digits, as BMW's tools print them, with their state
  (active, stored, pending) and the catalogue's title for them. Choose one
  for what the unit keeps of it: how often it occurred, its first and last
  mileage, BMW's urgency (next service, next stop, at once) and its OBD
  code, whose description and likely causes then describe it; then what its
  status says (failing now, confirmed, warning light, tested since the last
  clear).
- **Type:** from how BMW numbers its codes: network faults
  (0xC90000-0xEFFFFF) and the unit itself (0x02xxxx) in every unit, and the
  engine computer's ranges (fuel system, ignition and misfires, valve timing,
  exhaust, engine oil...). The other units keep their codes in one mixed
  range: their role is the type. A code the catalogue does not name shows
  its type, and the page names the search for the exact meaning.
- **OBD codes** (engine, second engine, gearbox): P0301 and the like,
  stored, pending or permanent, each with its title and likeliest causes
  ([OBDex](https://github.com/foerbsnavi/OBDex), CC0, 9,533 generic codes).
  Needs NBT Manager with bridge 1.13; a permanent code stays after a clear
  until the unit sees the repair work.
- **No answer:** a unit this car does not have, or the ignition is off: the
  engine, gearbox and chassis units sleep then, while the body controller
  still answers. The screen says so when the engine computer is silent.
- **Which way:** the car's gateway, or the head unit's own link when the
  gateway is out of reach (nothing in the OBD port); the list's second line
  names it.
- **Units to read:** the last row of the list turns units on or off for
  Read all (every unit until changed; one always stays on). A unit turned
  off is still read when opened on its own. The choice is kept for the next
  start.
- **Clearing:** every code of one unit, after a second confirmation; NBT
  Manager allows it only while the car stands still.
- **Permissions shown before install:** engine data, phone screen; can clear
  fault codes (when parked).

## Controls

| Action | iDrive controller | Desktop |
| --- | --- | --- |
| Move | Turn, or tilt up/down | Up, Down |
| Choose | Push | Return |
| Back, and out from the list | BACK | Backspace |
| Quit from anywhere | BACK, long hold | Escape |
| Your iDrive favourite (NBT EVO, NBT Manager 0.57) | Number keys 1-8 | - |

**Phone:** NBT Manager app › Car › Diagnostics › Phone page: Read all
units; tap a unit for its codes and Clear (asked twice); tap a code for its
page and a Google search for it; Units to read: tap a unit to turn it on or
off for Read all.

<a id="the-original-nbt"></a>

## The NBT

The same application, built for that unit's Intel CPU; the pages are drawn by
the CPU (its graphics have no shader compiler). NBT Manager sends the requests
the same way as on NBT EVO: through the car's gateway, or the head unit's MOST
diagnosis tunnel. Whether the gateway answers that head unit is not known yet:
when nothing answers, the units say "no gateway" (or "not reached" through
the tunnel), as on an NBT EVO car where NBT Manager reaches no gateway.

## Build

Coding agents: [AGENTS.md](AGENTS.md).

Needs the NBT App SDK next to this repository (`../sdk`, or `NBT_SDK_DIR`)
with its submodules (LVGL among them), this repository's submodules (`git
submodule update --init`), gcc, Python 3, and the X11, EGL and GLESv2
development files; Xvfb for the tests.

```sh
make -j"$(nproc)" host test test-asan check-static-init   # host binary and tests
./build/nbt-diagnostics-host                                    # on the desktop (X11); Escape closes it
```

The tests start the desktop build as NBT Manager does: a health check without
a window, then a launch under Xvfb. The package test needs NBT Manager's
checkout (`../manager`, or `NBT_MGR_DIR`) with `nbt-verify` built
(`make -C ../manager host`); it is skipped without.

Head unit, with the NBT toolchain (`make -C ../sdk toolchain` once):

```sh
make -j"$(nproc)" module                              # build/nbt-diagnostics.so
make vm-test                                          # its health check in the SDK's VM
make APP_KEY=/path/to/apps-signing-key.pem package    # build/diagnostics-<version>.nbt
```

The NBT: add `QNX_CPU=x86 BUILD_DIR=build/x86` to these
(`build/x86/diagnostics-<version>-x86.nbt`).

`release/package.args` describes the package: the id, the capabilities and
the settings. `release/sdk.ref` is the SDK commit CI and releases build
against. `make notice` writes `legal/NOTICE.txt`; `make test` fails when it
lags.

## Your own key

Without NBTFoundry's apps key, sign with a key of your own and add it to your
car once (an NBT Manager with developer keys):

```sh
openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out ~/.nbt/diagnostics-key.pem  # keep it private
openssl pkey -in ~/.nbt/diagnostics-key.pem -pubout -out release/developer-public.pem
make APP_KEY=~/.nbt/diagnostics-key.pem package
```

- **On the car:** copy `release/developer-public.pem` to the phone; in the
  NBT Manager app, Car › Manage › Developer keys › Pick a key file, then
  confirm the same fingerprint on the car. Packages signed with that key then
  install from the phone.
- **Releases from CI:** the private key, base64, as `APPS_SIGNING_KEY` in the
  `release` environment, and `public-key: release/developer-public.pem` under
  `with:` in `.github/workflows/release.yml`.

## Layout

| Path | Contents |
| --- | --- |
| `src/main.cpp` | The bridge, the window (the SDK's `nbt::ui::Window`), the loop |
| `src/screen.*` | The pages (the SDK's UI kit) and what the controls do on them |
| `src/scanner.*`, `src/units.*` | The requests, on their own thread; the units, codes and texts |
| `text/`, `src/text.*`, `src/i18n.*` | The texts in NBT Manager's languages (`text/`, `make text`) and how they are filled |
| `src/fonts/`, `src/fault_fonts/`, `src/fault_fonts.*` | Fonts: the texts' Chinese, Japanese and Korean (`make text`), the fault titles' (`make title-fonts`) after the kit's |
| `src/phone_page.*` | The page in the phone app |
| `src/obd.*`, `src/generated/obd_text.cpp` | OBD codes: parsing, and their texts (written by `tools/make_obd_text.py` from an OBDex checkout; then `make notice`) |

## The form

A module: NBT Manager's `nbt-runner` loads it and passes it the diagnostics
(bridge 1.26; the SDK's `docs/native-apps.md`). `FORM=guest` or `FORM=native`
builds the other forms from the same sources.

## Releases

`.github/workflows/ci.yml` runs the host tests, the same under ASan/UBSan and
the head-unit builds on every push and pull request. A `vX.Y.Z` tag runs
`.github/workflows/release.yml`: NBT Manager's application release workflow
builds the payload, signs it with the apps key after a maintainer approves
the run (the `release` environment, secret `APPS_SIGNING_KEY`) and publishes
`diagnostics-X.Y.Z.nbt` and `diagnostics-X.Y.Z-x86.nbt` (the NBT, the
same sources), sequence `X*1000000 + Y*1000 + Z`.

## License

Copyright (c) 2026 Fabien Poussin. Original code, tests, build scripts and
documentation are licensed under **MPL-2.0**; see [LICENSE](LICENSE).

Original NBTFoundry logos and artwork are MPL-2.0; copyright permission for
artwork does not grant trademark rights or imply endorsement by BMW AG.

See [legal/README.md](legal/README.md) for third-party license notices.

## Fault descriptions

The package includes twelve compressed SQLite catalogues: English, German,
French, Italian, Spanish, Simplified Chinese, Japanese, Czech, Polish,
Portuguese, Russian and Korean. On launch it reads `NBT_LANGUAGE` from NBT
Manager (0.21.0 or later); `zh` selects `zh-cn`, and `zh-TW` shows English
titles, as the data set has no others for Taiwan.
Missing languages or individual translations fall back to English. A fault
absent from both catalogues keeps its existing category and web search.
The screen and phone interface, fault states, occurrence counts, mileage history,
and clearing confirmations follow the same language. Generic OBD descriptions
and likely causes keep their English source text.

The databases remain compressed in `NBT_ASSETS_DIR`. Statically linked SQLite
and Zstandard open the selected catalogue and English in memory, without
writing an uncompressed database to disk. They are read once the application
is ready and its first page shown, on a thread of their own (seconds on a
busy head unit): a code read before shows "Loading" where its title goes. `make package-assets` stages only
these languages; source databases retain the translation IDs.
`make fault-assets` regenerates them; `make title-fonts` draws every character
of their titles, at the size of the kit's line font, into `src/fault_fonts`
(Pillow, fontTools and Noto Sans CJK Regular 2.004): fallbacks after the
kit's fonts.

The interface texts are `text/<language>.txt`, in the SDK's format (one
`key = text` per line, `{1}` and `{2}` filled at run time). `make text`
generates `src/text.*` and the fonts of their Chinese, Japanese and Korean
characters (the SDK's `tools/ui_text.py` and `tools/make_ui_fonts.py`);
`make test` checks both. The status line NBT Manager shows is English ASCII,
not a text of the catalog. `make vm-languages` checks that every language
draws identical pixels on the desktop and QNX (ARM, and x86 with
`QNX_CPU=x86 BUILD_DIR=build/x86`).
