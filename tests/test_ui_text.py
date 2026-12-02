# SPDX-License-Identifier: MPL-2.0
import ast
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import unittest
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import ui_text

class UiTextTest(unittest.TestCase):
    def test_complete_catalogues_and_generated_tables(self):
        catalogs = ui_text.load()
        self.assertEqual(len(catalogs), 7)
        self.assertGreater(len(catalogs["en"]), 100)
        subprocess.run([sys.executable, str(ROOT / "tools/ui_text.py"), "--check"], check=True)
        for file in ("units.cpp", "view.cpp", "phone_page.cpp", "obd.cpp", "main.cpp"):
            source = (ROOT / "src" / file).read_text()
            for literal in re.findall(r'tr\(("(?:\\.|[^"\\])*")\)', source):
                self.assertIn(ast.literal_eval(literal), catalogs["en"], file)

    def test_translated_glyphs_and_confirmation_lengths(self):
        glyphs = json.loads((ROOT / "src/fonts/glyphs.json").read_text())["characters"]
        catalogs = ui_text.load()
        for lang, catalog in catalogs.items():
            face = "sc" if lang == "zh" else "jp" if lang == "ja" else "latin"
            supported = set(glyphs[face]) | {chr(c) for c in range(32, 127)} | {"°", "•"}
            missing = {c for text in catalog.values() for c in text if c not in supported}
            self.assertEqual(missing, set(), lang)
            self.assertLessEqual(len(catalog["active: failing now. stored: failed before, not now. pending: seen, not confirmed."].encode()), 120)
            for role in ("engine", "second engine", "gearbox", "transfer case", "stability", "airbags", "steering", "body"):
                value = catalog["Clear every fault code of %s (%s)? Only while the car stands still."] % ("DME2", catalog[role])
                self.assertLessEqual(len(value.encode()), 120, (lang, role))

APP = Path(os.environ.get("NBT_DIAGNOSTICS_APP", ROOT / "build/nbt-diagnostics-host"))
PROBE = APP.parent / ("ui-probe-asan" if APP.name.endswith("asan") else "ui-probe")

@unittest.skipUnless(PROBE.exists(), "build the UI formatting probe")
class UiFormattingTest(unittest.TestCase):
    def run_probe(self, language, count, size=240):
        return subprocess.check_output([str(PROBE), language, str(count), str(size)], text=True).splitlines()

    def test_counts_and_english_fallback(self):
        for lang, catalog in ui_text.load().items():
            for count in (0, 1, 5, 255):
                key = "Seen %d times or more." if count >= 255 else "Seen %d time." if count == 1 else "Seen %d times."
                self.assertEqual(self.run_probe(lang, count)[:2], [lang, catalog[key] % count])
        self.assertEqual(self.run_probe("fr-FR", 1)[:2], ["en", "Seen 1 time."])

    def test_truncation_always_keeps_utf8_and_the_buffer_boundary(self):
        for lang in ui_text.LANGUAGES:
            for size in range(1, 32):
                lines = self.run_probe(lang, 5, size)
                for line in lines[1:]:
                    self.assertLess(len(line.encode()), size)
