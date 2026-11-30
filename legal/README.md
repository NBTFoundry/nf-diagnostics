<!-- SPDX-License-Identifier: MPL-2.0 -->
# License notices

The repository's original work is licensed as described in its root README and LICENSE. Third-party components retain their own licenses and copyright notices, collected in [NOTICE.txt](NOTICE.txt) (written by `make notice`, `tools/make_notice.py`). Original NBTFoundry artwork is MPL-2.0.

| Component | Licence | Text |
| --- | --- | --- |
| This application (`src/`, `tests/`, `tools/`, build files) | MPL-2.0 | [LICENSE](../LICENSE) |
| OBD code titles and causes (`src/generated/obd_text.cpp`, from [OBDex](https://github.com/foerbsnavi/OBDex)) | CC0-1.0 | [CC0-1.0](../LICENSES/CC0-1.0.txt); NOTICE.txt |
| LVGL (`third_party/lvgl`, a submodule), the screen's widgets and renderer | MIT | [MIT](../LICENSES/MIT.txt); NOTICE.txt |
| Montserrat and Font Awesome, LVGL's built-in fonts | OFL-1.1; Font Awesome Free | [OFL-1.1](../LICENSES/OFL-1.1.txt); NOTICE.txt |
| NBT App SDK and its third-party parts | MPL-2.0; MIT, public domain | [MPL-2.0](../LICENSES/MPL-2.0.txt); NOTICE.txt |
| picolibc (the NBT toolchain's C library, linked into a module or a guest) | BSD-style | NOTICE.txt |
| compiler-rt, libc++, libc++abi, libunwind (linked in) | Apache-2.0 WITH LLVM-exception | no attribution owed in binaries |

The notices are a snapshot of the current dependencies. Update them when changing a bundled dependency, the SDK commit or the toolchain.

See [DISCLAIMER.md](../DISCLAIMER.md) for head-unit risks and warranty and liability terms.
