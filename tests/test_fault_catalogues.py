# SPDX-License-Identifier: MPL-2.0
"""Exercise the actual static SQLite/Zstandard reader, including absent titles,
malformed frames, language mapping, and the glyph coverage of shipped data."""
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "data/fault_text/assets"
# The kit's Latin fonts draw these (tools/make_title_fonts.py).
KIT = {chr(c) for c in (*range(0x100, 0x180), 0x401, *range(0x410, 0x450), 0x451)}
LANGUAGES = ("en", "de", "fr", "it", "es", "zh-cn", "ja", "cs", "pl", "pt", "ru", "ko")
APP = Path(os.environ.get("NBT_DIAGNOSTICS_APP", ROOT / "build/nbt-diagnostics-host"))
PROBE = APP.parent / ("fault-probe-asan" if APP.name.endswith("asan") else "fault-probe")

@unittest.skipUnless(PROBE.exists(), "build the catalogue probe")
class FaultCataloguesTest(unittest.TestCase):
    def lookup(self, assets, language, address=0x12, code=0x120308):
        return subprocess.check_output([str(PROBE), str(assets), language, f"{address:x}", f"{code:x}"], text=True).splitlines()

    def write(self, folder, language, rows):
        path = folder / "titles.sqlite"
        with sqlite3.connect(path) as db:
            db.execute("CREATE TABLE fault(address INTEGER, code INTEGER, title TEXT)")
            db.executemany("INSERT INTO fault VALUES(?, ?, ?)", rows)
        (folder / (language + ".sqlite.zst")).write_bytes(subprocess.check_output(["zstd", "-q", "-c", str(path)]))
        path.unlink()

    def test_missing_language_and_entry_fall_back_to_english(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            self.write(tmp, "en", [(18, 0x120308, "English"), (18, 0x120309, "Fallback")])
            self.write(tmp, "fr", [(18, 0x120308, "Français")])
            self.assertEqual(self.lookup(tmp, "fr"), ["fr", "Français"])
            self.assertEqual(self.lookup(tmp, "fr", code=0x120309), ["fr", "Fallback"])
            self.assertEqual(self.lookup(tmp, "ja"), ["en", "English"])
            self.assertEqual(self.lookup(tmp, "../../fr"), ["en", "English"])
            self.assertEqual(self.lookup(tmp, "auto"), ["en", "English"])
            self.assertEqual(self.lookup(tmp, "zh-TW"), ["en", "English"])
            self.assertEqual(self.lookup(tmp, "fr", code=0xFFFFFF), ["fr", "<missing>"])
            self.assertEqual(self.lookup(tmp, "fr", address=0x29), ["fr", "<missing>"])
            (tmp / "fr.sqlite.zst").write_bytes(b"corrupt frame")
            self.assertEqual(self.lookup(tmp, "fr"), ["en", "English"])
            (tmp / "en.sqlite.zst").unlink()
            self.assertEqual(self.lookup(tmp, "fr"), ["en", "<missing>"])

    def test_all_shipped_catalogues_and_fonts(self):
        self.assertEqual({p.name for p in ASSETS.iterdir()}, {lang + ".sqlite.zst" for lang in LANGUAGES})
        glyphs = json.loads((ROOT / "src/fault_fonts/glyphs.json").read_text())["characters"]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "titles.sqlite"
            for lang in LANGUAGES:
                with self.subTest(language=lang):
                    raw = subprocess.check_output(["zstd", "-dq", "-c", str(ASSETS / (lang + ".sqlite.zst"))])
                    path.write_bytes(raw)
                    with sqlite3.connect(path) as db:
                        self.assertEqual(db.execute("PRAGMA quick_check").fetchone()[0], "ok")
                        title = db.execute("SELECT title FROM fault WHERE address=18 AND code=? ORDER BY rowid LIMIT 1", (0x120308,)).fetchone()[0]
                        code = "zh" if lang == "zh-cn" else lang
                        self.assertEqual(self.lookup(ASSETS, code), [code, title])
                        face = {"zh-cn": "sc", "ja": "jp", "ko": "kr"}.get(lang, "latin")
                        supported = set(glyphs[face]) | {chr(c) for c in range(32, 127)} | {"°", "•"} | KIT
                        missing = {c for (text,) in db.execute("SELECT title FROM fault") for c in text if c not in supported}
                        self.assertEqual(missing, set())
