#!/usr/bin/env python3
"""Verify the delivered source package, not the user's saved game or atlas files."""
from pathlib import Path
import hashlib
import json
import sys


def main() -> int:
    root = Path(__file__).resolve().parents[1]
    try:
        manifest = json.loads((root / "verification/source_hashes.json").read_text())
        errors = []
        for name, expected in manifest["files"].items():
            file = root / name
            if not file.is_file():
                errors.append(f"Missing: {name}")
            elif hashlib.sha256(file.read_bytes()).hexdigest() != expected:
                errors.append(f"Different contents: {name}")
        if errors:
            print("\n".join(errors), file=sys.stderr)
            return 1
        print(f"PASS: {len(manifest['files'])} packaged files match their SHA-256 hashes")
        print("Additional old files are ignored. build.bat uses only the explicit current source list.")
        return 0
    except (OSError, ValueError, KeyError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
