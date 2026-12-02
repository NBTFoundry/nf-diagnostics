#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Check every translated initial screen's pixels against its QNX ARM frame."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
from ui_text import LANGUAGES
ROOT = Path(__file__).resolve().parents[1]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--native", type=Path, required=True)
    parser.add_argument("--sdk", type=Path, required=True)
    args = parser.parse_args()
    commands, expected = [], []
    for language in LANGUAGES:
        frame = subprocess.check_output([sys.executable, str(ROOT / "tools/first_frame.py"), str(args.host.resolve())],
                                        env=dict(os.environ, NBT_LANGUAGE=language), text=True).strip()
        print(language, frame, flush=True)
        expected += ["-x", frame]
        commands += ["-c", f"NBT_LANGUAGE={language} NBT_LAUNCH=check NBT_DATA_DIR=/dev/shmem {args.native.name} &",
                     "-c", "waitfor /none 4", "-c", f"slay -s TERM {args.native.name}"]
    subprocess.run([str(args.sdk.resolve() / "tools/qnx65-vm/run.sh"), *commands, *expected, str(args.native.resolve())],
                   env=dict(os.environ, QEMU_RUN_SECS="120"), check=True)

if __name__ == "__main__":
    main()
