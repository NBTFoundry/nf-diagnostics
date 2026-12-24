#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Writes the package assets from the per-language databases in
data/fault_text: data/fault_text/assets/<language>.sqlite.zst, one file per
language in LANGUAGES, each a runtime database `fault(address, code, title)`
deduplicated over its ECU variants and zstd compressed as the manager's
zstd frame takes it (same options as its packaging).

    git lfs pull -I data/fault_text
    tools/make_fault_assets.py [--out data/fault_text/assets] [--source data/fault_text]
                               [--languages en,de,fr,it,es,zh-cn,ja,cs,pl,pt,ru,ko]

The source databases keep the ids; these files answer one question only —
the title of `code` at `address` — so they carry none, and the duplicates
across variants (183k rows for ~127k distinct ones) are dropped. The
application reads its Manager language from NBT_ASSETS_DIR and falls back
to `en` when its language or an individual title is missing. Rows for one
code put its most common title first, with alphabetical ties.
"""
import argparse
from pathlib import Path
import shutil
import sqlite3
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
# The manager's frame, so the same bytes for the same file (package.py).
ZSTD_ARGS = ("-19", "--zstd=wlog=23", "--single-thread", "--no-progress", "-q", "-c")
LFS_POINTER = b"version https://git-lfs.github.com/spec/v1"
# The languages packaged; en is the one every other falls back to (zh-tw's
# titles are English in the data set: no file).
LANGUAGES = ("en", "de", "fr", "it", "es", "zh-cn", "ja", "cs", "pl", "pt", "ru", "ko")


def runtime_database(source: Path, path: Path) -> tuple[int, int]:
    """Writes the deduplicated runtime database; (rows, bytes)."""
    if not source.is_file():
        sys.exit(f"{source}: no such database")
    with source.open("rb") as head:
        if head.read(len(LFS_POINTER)) == LFS_POINTER:
            sys.exit(f"{source}: a git LFS pointer, run: git lfs pull -I {source.parent.name}")
    if path.exists():
        path.unlink()
    src = sqlite3.connect(f"file:{source}?mode=ro", uri=True)
    out = sqlite3.connect(path)
    out.execute("PRAGMA page_size = 4096")
    out.execute("PRAGMA temp_store = MEMORY")
    out.execute("CREATE TABLE fault (address INTEGER NOT NULL, code INTEGER NOT NULL,"
                " title TEXT NOT NULL)")
    counts = {}
    for address, code, title, count in src.execute(
            "SELECT address, code, title, count(*) FROM fault_code"
            " WHERE address IS NOT NULL GROUP BY address, code, title"):
        # Single-line UTF-8 titles; keep visible wording and combine variants.
        # U+F02D is a Symbol font's hyphen (private use: no font draws it).
        title = title.replace("\uf02d", "-").replace("\u200b", "").replace("\u200c", "")
        title = " ".join(title.split())
        key = address, code, title
        counts[key] = counts.get(key, 0) + count
    # The first row of a code is its most common title, then lexical ties.
    rows = sorted(counts, key=lambda row: (row[0], row[1], -counts[row], row[2]))
    out.executemany("INSERT INTO fault VALUES (?, ?, ?)", rows)
    out.execute("CREATE INDEX idx_fault ON fault(address, code)")
    out.commit()
    out.execute("VACUUM")
    out.close()
    src.close()
    return len(rows), path.stat().st_size


def zstd_file(source: Path, path: Path) -> int:
    program = shutil.which("zstd")
    if not program:
        sys.exit("zstd is missing: install it (the package writer needs it too)")
    result = subprocess.run([program, *ZSTD_ARGS, str(source)], stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE)
    if result.returncode:
        sys.exit("zstd failed: " + result.stderr.decode("utf-8", "replace").strip())
    path.write_bytes(result.stdout)
    return len(result.stdout)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=ROOT / "data/fault_text")
    parser.add_argument("--out", type=Path, default=ROOT / "data/fault_text/assets")
    parser.add_argument("--languages", default=",".join(LANGUAGES),
                        help="comma separated; en is always included and is the fallback")
    args = parser.parse_args()
    wanted = [language.strip() for language in args.languages.split(",") if language.strip()]
    for language in ("en", *wanted):
        if language not in wanted:
            wanted.insert(0, language)
    for language in list(wanted):
        if not (args.source / f"{language}.sqlite").is_file():
            if language == "en":
                sys.exit(f"no English database in {args.source}")
            print(f"{language}: no database, skipped (the application falls back to en)")
            wanted.remove(language)
    args.out.mkdir(parents=True, exist_ok=True)
    total_rows = total_zstd = 0
    with tempfile.TemporaryDirectory() as temporary:
        for language in wanted:
            source = args.source / f"{language}.sqlite"
            runtime = Path(temporary) / f"{language}.sqlite"
            rows, raw = runtime_database(source, runtime)
            stored = zstd_file(runtime, args.out / f"{language}.sqlite.zst")
            runtime.unlink()
            total_rows += rows
            total_zstd += stored
            print(f"{language:6} {rows:7d} rows  {raw / 1048576:5.1f} MiB -> "
                  f"{stored / 1048576:4.2f} MiB")
    print(f"{len(wanted)} languages, {total_rows} rows, "
          f"{total_zstd / 1048576:.1f} MiB in {args.out.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
