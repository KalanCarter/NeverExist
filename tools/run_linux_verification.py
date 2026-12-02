#!/usr/bin/env python3
"""Reproduce non-Windows checks. Not the Windows build script.

Optional --exe executes selected routines from YOUR hash-verified executable
in an isolated Linux x86-64 harness with mock Cocos collections/rendering.
Never downloads or redistributes the game's binary.
"""
from __future__ import annotations
import argparse
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def run(arguments: list[str], cwd: Path) -> None:
    print("+ " + " ".join(arguments), flush=True)
    subprocess.run(arguments, cwd=cwd, check=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, help="Optional original GeometryDash.exe, exact audited SHA256 required")
    parser.add_argument("--compiler", default="g++")
    args = parser.parse_args()
    if platform.system() != "Linux" or platform.machine() not in ("x86_64", "AMD64"):
        parser.error("This developer harness requires Linux x86-64. Windows users run build.bat instead.")
    if not shutil.which(args.compiler):
        parser.error(f"Compiler not found: {args.compiler}")
    flags = [args.compiler, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror"]
    try:
        with tempfile.TemporaryDirectory(prefix="neverexist-verification-") as folder:
            work = Path(folder)
            jobs = [
                ("core", "tests/core_tests.cpp", [], []),
                ("cloud-codec", "tests/cloud_codec_tests.cpp", [], []),
                ("receivers", "tests/abi_receiver_tests.cpp", ["-DNE_HOST_SYNTAX", "-I" + str(ROOT / "tests/mock_windows")], []),
                ("reconstruction", "GDSmartTemplate_NeverExist.cpp", [], ["--test"]),
                ("bridge", "GDST_Bridge.cpp", ["-DGDST_SELFTEST", "-I" + str(ROOT / "tests/mock_windows")], []),
            ]
            for name, source, extra, options in jobs:
                binary = work / name
                run(flags + extra + [str(ROOT / source), "-o", str(binary)], work)
                run([str(binary)] + options, work)
            run([sys.executable, str(ROOT / "tests/test_atlas_assets.py")], work)
            for source in ("GDST_Integrated.cpp", "GDST_Game_Loader.cpp"):
                run(flags + ["-DNE_HOST_SYNTAX", "-I" + str(ROOT / "tests/mock_windows"),
                             "-fsyntax-only", str(ROOT / source)], work)
            if args.exe:
                mapped = work / "mapped_image.bin"
                run([sys.executable, str(ROOT / "tools/verify_native.py"), str(args.exe.resolve()),
                     "--mapped-image", str(mapped)], work)
                binary = work / "algorithms"
                run(flags + [str(ROOT / "tests/native_algorithms_linux.cpp"), "-o", str(binary)], work)
                run([str(binary), str(mapped)], work)
                binary = work / "adapter"
                run(flags + ["-DNE_HOST_SYNTAX", "-I" + str(ROOT / "tests/mock_windows"),
                             "-ffunction-sections", "-fdata-sections", str(ROOT / "tests/native_adapter_linux.cpp"),
                             "-Wl,--gc-sections", "-o", str(binary)], work)
                run([str(binary), str(mapped)], work)
                binary = work / "cloud-adapter"
                run(flags + ["-DNE_HOST_SYNTAX", "-I" + str(ROOT / "tests/mock_windows"),
                             "-ffunction-sections", "-fdata-sections", str(ROOT / "tests/cloud_adapter_linux.cpp"),
                             "-Wl,--gc-sections", "-o", str(binary)], work)
                run([str(binary), str(mapped)], work)
        print("PASS: requested Linux checks completed; this is not a Windows or OpenGL test.")
        return 0
    except (OSError, subprocess.CalledProcessError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
