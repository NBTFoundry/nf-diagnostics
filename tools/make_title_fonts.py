#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Generates the fault titles' fonts (src/fault_fonts): every character of
the title databases (data/fault_text/assets) beyond ASCII, at the
sizes of the UI kit's line font (14 px, and 28 px on the car's panel), where
the titles appear. They are fallbacks after the kit's fonts (src/fault_fonts.cpp):
the screen's own texts take the application's font set (make text).

    tools/make_title_fonts.py --cjk /usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc

Uses Pillow and fontTools; NotoSansCJK-Regular.ttc (SIL OFL 1.1). SC, JP and
KR use their native Noto forms, the Latin languages' (and Russian's) rarer
characters JP's.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sqlite3
import subprocess
import tempfile
from fontTools.ttLib import TTCollection, TTFont
from PIL import Image, ImageDraw, ImageFont
ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "src/fault_fonts"
SIZES = (14, 28)
LANGUAGES = ("en", "de", "fr", "it", "es", "zh-cn", "ja", "cs", "pl", "pt", "ru", "ko")
FACES = {"zh-cn": "sc", "ja": "jp", "ko": "kr"}  # the others: latin
# What the kit's Latin fonts hold (docs/ui.md of the SDK) and Noto Sans CJK
# mostly lacks: Latin Extended-A and the Russian alphabet.
KIT = {chr(c) for c in (*range(0x100, 0x180), 0x401, *range(0x410, 0x450), 0x451)}
FAMILIES = {"sc": "Noto Sans CJK SC", "kr": "Noto Sans CJK KR"}  # the others: JP

class Source:
    """One face: its tables (fontTools) and its outlines at a size (Pillow)."""

    def __init__(self, path, family=None):
        self.path = str(path)
        if family is None:
            self.index, self.font = 0, TTFont(self.path, lazy=True)
        else:
            fonts = TTCollection(self.path, lazy=True).fonts
            names = [f["name"].getDebugName(1) for f in fonts]
            if family not in names:
                raise SystemExit(f"make_fonts: {path} has no {family}")
            self.index = names.index(family)
            self.font = fonts[self.index]
        self.cmap = self.font.getBestCmap()
        self.upem = self.font["head"].unitsPerEm
        self.revision = round(self.font["head"].fontRevision, 3)

    def at(self, size):
        return ImageFont.truetype(self.path, size=size, index=self.index,
                                  layout_engine=ImageFont.Layout.BASIC)

    def advance(self, char, size):
        return self.font["hmtx"][self.cmap[ord(char)]][0] * size / self.upem

def render(source, image_font, char, size):
    """(adv_w in 1/16 px, box_w, box_h, ofs_x, ofs_y, 4-bit pixels) of `char`."""
    x0, y0, x1, y1 = image_font.getbbox(char, anchor="ls")
    adv = round(source.advance(char, size) * 16)
    if x1 <= x0 or y1 <= y0:
        return adv, 0, 0, 0, 0, []
    image = Image.new("L", (x1 - x0, y1 - y0), 0)
    ImageDraw.Draw(image).text((-x0, -y0), char, font=image_font, fill=255, anchor="ls")
    box = image.getbbox()
    if not box:
        return adv, 0, 0, 0, 0, []
    image = image.crop(box)
    w, h = image.size
    left, top = x0 + box[0], y0 + box[1]  # top: y of the first row, baseline at 0, down positive
    pixels = [(v * 15 + 127) // 255 for v in image.tobytes()]
    return adv, w, h, left, -(top + h), pixels

def c_array(kind, name, values, per_line=16):
    lines = [f"static const {kind} {name}[] = {{"]
    for i in range(0, len(values), per_line):
        lines.append("    " + ", ".join(str(v) for v in values[i:i + per_line]) + ",")
    lines.append("};")
    return "\n".join(lines)

def write_font(name, size, glyphs, metrics, kerns, fallback, about):
    """`glyphs`: [(codepoint, adv, w, h, ofs_x, ofs_y, pixels)] sorted by code point."""
    bitmap, dscs = [], ["    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0}"]
    for cp, adv, w, h, ox, oy, pixels in glyphs:
        if not (0 <= adv < 4096 and w < 256 and h < 256 and -128 <= ox < 128 and -128 <= oy < 128):
            raise SystemExit(f"make_fonts: U+{cp:04X} does not fit LVGL's glyph descriptor")
        index = len(bitmap)
        packed = pixels + [0] * (len(pixels) % 2)
        bitmap += [f"0x{a << 4 | b:02x}" for a, b in zip(packed[::2], packed[1::2])]
        dscs.append(f"    {{.bitmap_index = {index}, .adv_w = {adv}, .box_w = {w}, .box_h = {h}, "
                    f".ofs_x = {ox}, .ofs_y = {oy}}} /* U+{cp:04X} */")
    # Sparse cmaps: each spans fewer than 65536 code points.
    cmaps, lists, start = [], [], 0
    codes = [g[0] for g in glyphs]
    while start < len(codes):
        end = start
        while end + 1 < len(codes) and codes[end + 1] - codes[start] < 65536:
            end += 1
        n = len(lists)
        lists.append(c_array("uint16_t", f"unicode_list_{n}", [c - codes[start] for c in codes[start:end + 1]]))
        cmaps.append(f"    {{.range_start = {codes[start]}, .range_length = {codes[end] - codes[start] + 1}, "
                     f".glyph_id_start = {start + 1}, .unicode_list = unicode_list_{n}, "
                     f".glyph_id_ofs_list = NULL, .list_length = {end - start + 1}, "
                     f".type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY}}")
        start = end + 1
    parts = [
        f"/* SPDX-License-Identifier: OFL-1.1\n * Generated by tools/make_title_fonts.py: do not edit.\n * {name}: {about}, {size} px, 4 bpp. */",
        "#ifdef LV_LVGL_H_INCLUDE_SIMPLE\n#include \"lvgl.h\"\n#else\n#include \"lvgl/lvgl.h\"\n#endif",
        c_array("LV_ATTRIBUTE_LARGE_CONST uint8_t", "glyph_bitmap", bitmap or ["0"]),
        "static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {\n" + ",\n".join(dscs) + "\n};",
        "\n".join(lists),
        "static const lv_font_fmt_txt_cmap_t cmaps[] = {\n" + ",\n".join(cmaps) + "\n};",
    ]
    kern_fields = ".kern_dsc = NULL, .kern_scale = 0, .kern_classes = 0,"
    parts.append("static const lv_font_fmt_txt_dsc_t font_dsc = {\n"
                 "    .glyph_bitmap = glyph_bitmap, .glyph_dsc = glyph_dsc, .cmaps = cmaps,\n"
                 f"    {kern_fields}\n"
                 f"    .cmap_num = {len(cmaps)}, .bpp = 4, .bitmap_format = 0, .stride = 0,\n}};")
    if fallback:
        parts.append(f"extern const lv_font_t {fallback};")
    parts.append(
        f"const lv_font_t {name} = {{\n"
        "    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,\n"
        "    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,\n"
        f"    .line_height = {metrics['line_height']},\n    .base_line = {metrics['base_line']},\n"
        f"    .cap_height = {metrics['cap_height']},\n    .x_height = {metrics['x_height']},\n"
        "    .subpx = LV_FONT_SUBPX_NONE,\n"
        f"    .underline_position = {metrics['underline_position']},\n"
        f"    .underline_thickness = {metrics['underline_thickness']},\n"
        "    .static_bitmap = 1,\n    .dsc = &font_dsc,\n"
        f"    .fallback = {'&' + fallback if fallback else 'NULL'},\n    .user_data = NULL,\n}};")
    (OUT / f"{name}.c").write_text("\n\n".join(p for p in parts if p) + "\n", encoding="utf-8")

def line_metrics(source, glyphs, size):
    """The line for `glyphs` (what the screen's own texts draw), with the Latin
    face's cap height, x-height and underline. A rarer glyph of the Latin font
    (a phone named "Åsa") may reach a pixel beyond it; LVGL's built-in fonts
    are measured the same way, over ASCII."""
    top = max((g[5] + g[3] for g in glyphs if g[3]), default=size)
    bottom = min((g[5] for g in glyphs if g[3]), default=0)
    os2, post = source.font["OS/2"], source.font["post"]
    return {"line_height": top - bottom, "base_line": -bottom,
            "cap_height": round(os2.sCapHeight * size / source.upem),
            "x_height": round(os2.sxHeight * size / source.upem),
            "underline_position": round(post.underlinePosition * size / source.upem),
            "underline_thickness": max(1, round(post.underlineThickness * size / source.upem))}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cjk", type=Path, required=True)
    args = parser.parse_args()
    needs = {"latin": set(), "sc": set(), "jp": set(), "kr": set()}
    with tempfile.TemporaryDirectory() as tmp:
        for language in LANGUAGES:
            raw = subprocess.check_output(["zstd", "-dq", "-c", str(ROOT / "data/fault_text/assets" / (language + ".sqlite.zst"))])
            path = Path(tmp) / "titles.sqlite"
            path.write_bytes(raw)
            with sqlite3.connect(path) as db:
                chars = {c for (title,) in db.execute("SELECT title FROM fault") for c in title
                         if ord(c) > 126 and ord(c) != 0xB0 and ord(c) != 0x2022 and c not in KIT}
            needs[FACES.get(language, "latin")].update(chars)
    for face in FACES.values():
        needs[face].update(needs["latin"])
    OUT.mkdir(exist_ok=True)
    manifest = {"source_sha256": hashlib.sha256(args.cjk.read_bytes()).hexdigest(), "characters": {}}
    for face, chars in needs.items():
        font = Source(args.cjk, FAMILIES.get(face, "Noto Sans CJK JP"))
        missing = {c for c in chars if ord(c) not in font.cmap}
        if missing:
            raise SystemExit("Noto lacks: " + repr(sorted(missing)))
        manifest["characters"][face] = "".join(sorted(chars))
        for size in SIZES:
            drawn = font.at(size)
            glyphs = [(ord(c),) + render(font, drawn, c, size) for c in sorted(chars)]
            metrics = line_metrics(font, glyphs, size)
            write_font(f"fault_font_{face}_{size}", size, glyphs, metrics, {}, None, "Noto Sans CJK " + face)
            print(face, size, len(glyphs), "glyphs")
    (OUT / "glyphs.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n")

if __name__ == "__main__":
    main()
