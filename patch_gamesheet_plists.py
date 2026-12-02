#!/usr/bin/env python3
"""Compatibility entry point: patch PLIST frame metadata, never PNG pixels."""
import sys
from tools.atlas_assets import main
if __name__ == "__main__":
    raise SystemExit(main(["--patch", *sys.argv[1:]]))
