#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Writes legal/NOTICE.txt: the notices the application's package carries.

Ours (MPL-2.0), the third-party notices of the NBT App SDK it links
(NBT_SDK_DIR, default ../sdk), and picolibc, which the NBT toolchain's
runtime links statically (NBT_TOOLCHAIN, default the SDK's installed
release), and LVGL with its built-in fonts (third_party/lvgl), read from the
submodule's own files, never retyped. Run again (`make notice`) when a dependency, the SDK or
the toolchain changes, and after tools/make_obd_text.py; with --check
(`make test`), fails when the file is out of date.
"""
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
SDK = Path(os.environ.get("NBT_SDK_DIR", ROOT.parent / "sdk"))
RULE = "\n" + "=" * 72 + "\n\n"

HEADER = """NBTFoundry

NBTFoundry nf-diagnostics
Copyright (c) 2026 Fabien Poussin
Original software: MPL-2.0. You may redistribute and modify it under that license.
This software comes WITHOUT ANY WARRANTY, to the extent permitted by law.
Original NBTFoundry artwork: MPL-2.0. Trademark rights are separate.
Source: https://github.com/NBTFoundry/nf-diagnostics
When redistributing binaries, include applicable notices and provide the source required by the component licenses.
"""


def toolchain() -> Path:
    if os.environ.get("NBT_TOOLCHAIN"):
        return Path(os.environ["NBT_TOOLCHAIN"])
    version = re.search(r"^NBT_TOOLCHAIN_VERSION := (\S+)", (SDK / "module/flags.mk").read_text(), re.M)
    return SDK / "toolchain" / f"nbt-toolchain-{version.group(1)}"


def lvgl_parts(lvgl: Path):
    """LVGL and what its built-in Montserrat fonts carry."""
    fonts = lvgl / "scripts/generators/built_in_font/font_license"
    return [
        "LVGL, the widgets and their software renderer (third_party/lvgl)\nhttps://github.com/lvgl/lvgl\n\n"
        + (lvgl / "LICENCE.txt").read_text(),
        "Montserrat Medium, LVGL's built-in text fonts\n\n" + (fonts / "Montserrat/OFL.txt").read_text(),
        "Font Awesome, the symbols in LVGL's built-in fonts\n\n"
        + (fonts / "FontAwesome5/LICENSE.txt").read_text(),
    ]


def obdex_commit() -> str:
    """The OBDex commit tools/make_obd_text.py read, from its output's header."""
    head = (ROOT / "src/generated/obd_text.cpp").read_text(errors="replace")[:400]
    found = re.search(r"from OBDex ([0-9a-f]{40})", head)
    if not found:
        sys.exit("src/generated/obd_text.cpp names no OBDex commit")
    return "commit " + found.group(1)


def main():
    runtime = toolchain() / "share/licenses/picolibc"
    if not runtime.is_dir():
        sys.exit(f"no picolibc notices in {runtime}: run make toolchain in the SDK or set NBT_TOOLCHAIN")
    sdk_notices = subprocess.run([sys.executable, str(SDK / "tools/third_party_notices.py")],
                                 check=True, capture_output=True, text=True).stdout
    parts = [
        HEADER,
        "Head-unit risk and disclaimer\n\n" + (ROOT / "DISCLAIMER.md").read_text().split("\n", 2)[2],
        "MPL-2.0: this application and the NBT App SDK (https://github.com/NBTFoundry/sdk)\n\n"
        + (ROOT / "LICENSES/MPL-2.0.txt").read_text(),
        *lvgl_parts(ROOT / "third_party/lvgl"),
        "SQLite, statically linked memory database reader (public domain)\n"
        "https://sqlite.org\n\n" + (ROOT / "third_party/sqlite/LICENSE.md").read_text(),
        "Zstandard 1.5.7, statically linked decoder (BSD-3-Clause)\n"
        "https://github.com/facebook/zstd\n\n" + (ROOT / "third_party/zstd/LICENSE").read_text(),
        "Noto Sans CJK Regular 2.004, title glyphs (SIL OFL 1.1)\n"
        "https://github.com/notofonts/noto-cjk\n\n" + (ROOT / "src/fonts/OFL-NotoSansCJK.txt").read_text(),
        "OBD-II code titles and likeliest causes (src/generated/obd_text.cpp), from OBDex\n"
        "https://github.com/foerbsnavi/OBDex, " + obdex_commit() + "\n"
        "Data dedicated to the public domain by its contributors (CC0-1.0); its descriptions are\n"
        "their own words, not SAE J2012's text.\n\n" + (ROOT / "LICENSES/CC0-1.0.txt").read_text(),
        sdk_notices,
        "picolibc, the C library of the NBT toolchain's runtime, linked statically "
        "(https://github.com/picolibc/picolibc)\n\n"
        + (runtime / "COPYING.picolibc").read_text() + RULE.lstrip("\n")
        + "picolibc's newlib-derived parts\n\n" + (runtime / "COPYING.NEWLIB").read_text(),
    ]
    text = "\n\n" + RULE.join(p.rstrip("\n") + "\n" for p in parts)
    text = "\n".join(line.rstrip() for line in text.split("\n"))
    out = ROOT / "legal/NOTICE.txt"
    if "--check" in sys.argv:
        if not out.exists() or out.read_text() != text:
            sys.exit("legal/NOTICE.txt is out of date: run make notice")
        return
    out.parent.mkdir(exist_ok=True)
    out.write_text(text)
    print(f"legal/NOTICE.txt: {len(parts)} sections")


if __name__ == "__main__":
    main()
