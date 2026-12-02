#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Stage exactly the seven Manager languages for a signed package."""
import argparse
from pathlib import Path
import shutil
import subprocess
from make_fault_assets import LANGUAGES, ROOT, LFS_POINTER


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=ROOT / "build/fault-assets")
    args = parser.parse_args()
    names = {code + ".sqlite.zst" for code in LANGUAGES}
    args.out.mkdir(parents=True, exist_ok=True)
    for path in args.out.iterdir():
        if path.name not in names:
            raise SystemExit(f"unexpected package asset: {path}")
    for name in sorted(names):
        path = ROOT / "data/fault_text/assets" / name
        with path.open("rb") as file:
            if file.read(len(LFS_POINTER)) == LFS_POINTER:
                raise SystemExit("fetch the compressed assets with git lfs pull")
        subprocess.run(["zstd", "-tq", str(path)], check=True)
        shutil.copyfile(path, args.out / name)
    print(f"Staged {len(names)} compressed language databases")

if __name__ == "__main__":
    main()
