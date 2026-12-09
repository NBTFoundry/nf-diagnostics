<!-- SPDX-License-Identifier: MPL-2.0 -->
# For coding agents

Diagnostics, an application for NBT Manager on the NBT App SDK: the fault
codes of eight control units through NBT Manager's diagnostics, on the
screen and the phone page. Native form only (README, "The form"). Check out,
next to this repository:

- [NBTFoundry/sdk](https://github.com/NBTFoundry/sdk) as `../sdk`, at the
  commit in `release/sdk.ref`, with its submodules (`git submodule update
  --init` there: LVGL for the UI kit); `make -C ../sdk toolchain` once for
  the head unit's builds.
- [NBTFoundry/manager](https://github.com/NBTFoundry/manager) as
  `../manager`, for packaging and its documentation.

## Where to look

- The SDK's API: `../sdk/docs/api.md`; its UI kit (`nbt::ui`, the screens):
  `../sdk/docs/ui.md`; the three forms (module, guest, native) and the
  toolchain: `../sdk/docs/native-apps.md`.
- What NBT Manager gives an application (capabilities, limits, permissions):
  `../manager/docs/app-bridge.md`.
- The SDK's skills, `../sdk/.claude/skills/<name>/SKILL.md`. Written for ports,
  they hold for new applications too; read the one for the task first:

| Task | Skill |
| --- | --- |
| The Makefile and builds | `port-build` |
| Controls: iDrive controller, gamepads, keyboard | `port-controls` |
| Screens, texts in seven languages, the phone page | `port-ui` |
| Tests without a car | `port-tests` |
| The package (`release/package.args`) | `port-package` |
| Licences and `legal/NOTICE.txt` | `port-licence` |
| Speed on the head unit | `port-perf` |
| A build or run problem on the head unit | `port-qnx-fixes` |
| CI and signed releases | `port-release` |
| A test in the car | `port-car-test` |
| Something the SDK or NBT Manager lacks | `port-sdk-gap` |

## Rules

- Before a commit: `make -j"$(nproc)" host test test-asan check-static-init`;
  `make notice` when a dependency, the SDK or the toolchain changes; `make
  text` after changing `text/` (needs Noto Sans CJK Regular).
- C++11 without exceptions or RTTI; nothing runs before `main` (no static
  constructors).
- Third-party code as git submodules in `third_party/`, unmodified.
- Never commit a private key; only `release/developer-public.pem`.
