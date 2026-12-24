#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Checks every language's pages (the health check's digests) on the car's
build in the SDK's VM against the desktop's. PROGRAM starts it there, FILES
go into the VM."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[1]
LANGUAGES = ("en", "fr", "de", "it", "es", "zh", "ja", "cs", "pl", "pt", "ru", "ko", "zh-TW")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--program", required=True)
    parser.add_argument("files", type=Path, nargs="+", metavar="FILES")
    parser.add_argument("--sdk", type=Path, required=True)
    args = parser.parse_args()
    commands, expected = [], []
    for language in LANGUAGES:
        frames = subprocess.check_output([sys.executable, str(ROOT / "tools/first_frame.py"), str(args.host.resolve())],
                                         env=dict(os.environ, NBT_LANGUAGE=language), text=True).split("\n")
        print(language, ", ".join(f for f in frames if f), flush=True)
        expected += [x for f in frames if f for x in ("-x", f)]
        commands += ["-c", f"NBT_LANGUAGE={language} NBT_LAUNCH=check NBT_DATA_DIR=/dev/shmem {args.program} &",
                     "-c", "waitfor /none 4", "-c", f"slay -s TERM {args.program.split()[0]}"]
    subprocess.run([str(args.sdk.resolve() / "tools/qnx65-vm/run.sh"), *commands, *expected,
                    *(str(f.resolve()) for f in args.files)],
                   env=dict(os.environ, QEMU_RUN_SECS="120"), check=True)

if __name__ == "__main__":
    main()
