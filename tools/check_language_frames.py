#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Checks every language's pages (the health check's digests) on the car's
build in the QNX 6.5 VM against the desktop's."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[1]
LANGUAGES = ("en", "fr", "de", "it", "es", "zh", "ja")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--native", type=Path, required=True)
    parser.add_argument("--sdk", type=Path, required=True)
    args = parser.parse_args()
    commands, expected = [], []
    for language in LANGUAGES:
        frames = subprocess.check_output([sys.executable, str(ROOT / "tools/first_frame.py"), str(args.host.resolve())],
                                         env=dict(os.environ, NBT_LANGUAGE=language), text=True).split("\n")
        print(language, ", ".join(f for f in frames if f), flush=True)
        expected += [x for f in frames if f for x in ("-x", f)]
        commands += ["-c", f"NBT_LANGUAGE={language} NBT_LAUNCH=check NBT_DATA_DIR=/dev/shmem {args.native.name} &",
                     "-c", "waitfor /none 4", "-c", f"slay -s TERM {args.native.name}"]
    subprocess.run([str(args.sdk.resolve() / "tools/qnx65-vm/run.sh"), *commands, *expected, str(args.native.resolve())],
                   env=dict(os.environ, QEMU_RUN_SECS="120"), check=True)

if __name__ == "__main__":
    main()
