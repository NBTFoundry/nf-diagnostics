# SPDX-License-Identifier: MPL-2.0
"""The texts (text/, the SDK's tools/ui_text.py): every one in use, the
phone's limits, and how counts fill them and cuts keep whole characters."""
import os
from pathlib import Path
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
LANGUAGES = ("en", "fr", "de", "it", "es", "zh", "ja", "cs", "pl", "pt", "ru", "ko", "zh-TW")
ROLES = ("engine", "second_engine", "gearbox", "transfer_case", "stability", "airbags", "steering",
         "body")


def catalog(language):
    """text/<language>.txt as {key: text}."""
    texts = {}
    for line in (ROOT / "text" / f"{language}.txt").read_text(encoding="utf-8").splitlines():
        key, sep, text = line.partition(" = ")
        if sep and not line.startswith("#"):
            texts[key] = text.rstrip()
    return texts


def fill(text, *values):
    for number, value in enumerate(values, 1):
        text = text.replace("{%d}" % number, str(value))
    return text


class UiTextTest(unittest.TestCase):
    def test_every_text_is_used(self):
        source = "".join(p.read_text() for p in (ROOT / "src").glob("*.cpp") if p.name != "text.cpp")
        used = set(re.findall(r"\bT_([A-Z0-9_]+)\b", source))
        unused = [key for key in catalog("en") if key.upper() not in used]
        self.assertEqual(unused, [])

    def test_the_phone_texts_fit_its_lines(self):
        """A phone page's text takes 120 bytes: the legend, what Units to read
        says and the question with each unit's role."""
        for language in LANGUAGES:
            texts = catalog(language)
            for key in ("phone_legend", "units_to_read_info"):
                self.assertLessEqual(len(texts[key].encode()), 120, (language, key))
            for role in ROLES:
                question = fill(texts["clear_question"], "DME2", texts["role_" + role])
                self.assertLessEqual(len(question.encode()), 120, (language, role))


APP = Path(os.environ.get("NBT_DIAGNOSTICS_APP", ROOT / "build/nbt-diagnostics-host"))
PROBE = APP.parent / ("ui-probe-asan" if APP.name.endswith("asan") else "ui-probe")


@unittest.skipUnless(PROBE.exists(), "build the UI formatting probe")
class UiFormattingTest(unittest.TestCase):
    def run_probe(self, language, count, size=240):
        return subprocess.check_output([str(PROBE), language, str(count), str(size)], text=True).splitlines()

    def test_counts_and_english_fallback(self):
        for language in LANGUAGES:
            texts = catalog(language)
            for count in (0, 1, 5, 255):
                key = "seen_255" if count >= 255 else "seen_once" if count == 1 else "seen_times"
                self.assertEqual(self.run_probe(language, count)[:2], [language, fill(texts[key], count)])
        self.assertEqual(self.run_probe("fr-FR", 1)[:2], ["en", "Seen 1 time."])

    def test_truncation_always_keeps_utf8_and_the_buffer_boundary(self):
        for language in LANGUAGES:
            for size in range(1, 32):
                lines = self.run_probe(language, 5, size)
                for line in lines[1:]:
                    self.assertLess(len(line.encode()), size)
