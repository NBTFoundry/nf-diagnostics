<!-- SPDX-License-Identifier: MPL-2.0 -->
# License notices

The repository's original work is licensed as described in its root README and LICENSE. Third-party components retain their own licenses and copyright notices, collected in [NOTICE.txt](NOTICE.txt) (written by `make notice`, `tools/make_notice.py`). Original NBTFoundry artwork is MPL-2.0.

| Component | Licence | Text |
| --- | --- | --- |
| This application (`src/`, `tests/`, `tools/`, build files) | MPL-2.0 | [LICENSE](../LICENSE) |
| OBD code titles and causes (`src/generated/obd_text.cpp`, from [OBDex](https://github.com/foerbsnavi/OBDex)) | CC0-1.0 | [CC0-1.0](../LICENSES/CC0-1.0.txt); NOTICE.txt |
| The texts' and the fault titles' fonts (`src/fonts`, `src/fault_fonts`), from Noto Sans CJK | OFL-1.1 | [OFL-1.1](../LICENSES/OFL-1.1.txt); NOTICE.txt |
| SQLite (`third_party/sqlite`), the fault titles' reader | public domain (blessing) | NOTICE.txt |
| Zstandard (`third_party/zstd`), the fault titles' decoder | BSD-3-Clause | NOTICE.txt |
| NBT App SDK and its third-party parts: its UI kit's LVGL 9 (MIT), Montserrat and Noto Sans CJK (OFL-1.1), Font Awesome | MPL-2.0; MIT, OFL-1.1, public domain | [MPL-2.0](../LICENSES/MPL-2.0.txt); NOTICE.txt |
| picolibc (the NBT toolchain's C library, linked into a module or a guest) | BSD-style | NOTICE.txt |
| compiler-rt, libc++, libc++abi, libunwind (linked in) | Apache-2.0 WITH LLVM-exception | no attribution owed in binaries |

The notices are a snapshot of the current dependencies. Update them when changing a bundled dependency, the SDK commit or the toolchain.

See [DISCLAIMER.md](../DISCLAIMER.md) for head-unit risks and warranty and liability terms.
