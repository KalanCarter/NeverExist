#!/usr/bin/env python3
"""Read-only verification of this mod's exact GeometryDash.exe ABI contract.

No external Python packages are required. --mapped-image is a developer-only
output for the Linux machine-code harness; it never changes the input EXE.
"""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_EXE = Path(r"C:\Program Files (x86)\Steam\steamapps\common\Geometry Dash\GeometryDash.exe")


class PE:
    """Minimal bounded PE32+ parser for identity, imports and unwind metadata."""
    def __init__(self, path: Path):
        self.path = Path(path)
        self.data = self.path.read_bytes()
        if self.data[:2] != b"MZ":
            raise ValueError("Not a DOS/PE executable")
        self.pe = self.unpack("<I", 0x3C)[0]
        if self.raw(self.pe, 4) != b"PE\0\0":
            raise ValueError("Invalid PE signature")
        self.machine, self.nsections, self.timestamp = self.unpack("<HHI", self.pe + 4)
        self.opt = self.pe + 24
        if self.unpack("<H", self.opt)[0] != 0x20B:
            raise ValueError("Expected PE32+ / x64")
        self.base = self.unpack("<Q", self.opt + 24)[0]
        self.image_size = self.unpack("<I", self.opt + 56)[0]
        self.header_size = self.unpack("<I", self.opt + 60)[0]
        option_size = self.unpack("<H", self.pe + 20)[0]
        if self.nsections > 96 or not 0 < self.image_size <= 256 * 1024 * 1024:
            raise ValueError("Unreasonable PE dimensions")
        self.sections = []
        for i in range(self.nsections):
            start = self.opt + option_size + i * 40
            name = self.raw(start, 8).split(b"\0")[0].decode("ascii", "replace")
            vs, va, rs, raw = self.unpack("<IIII", start + 8)
            self.raw(raw, rs)
            if va + rs > self.image_size:
                raise ValueError("Section extends beyond mapped image")
            self.sections.append(dict(name=name, vs=vs, va=va, rs=rs, raw=raw))
        self.imports = {}
        import_rva, import_size = self.directory(1)
        if import_rva:
            for index in range(min(1024, import_size // 20 + 1)):
                oft, _time, _chain, name, iat = struct.unpack("<IIIII", self.readr(import_rva + index * 20, 20))
                if not name:
                    break
                library = self.stringr(name)
                for k in range(65536):
                    value = self.u64r((oft or iat) + k * 8)
                    if not value:
                        break
                    symbol = f"#{value & 0xffff}" if value >> 63 else self.stringr(value + 2)
                    self.imports[self.base + iat + k * 8] = (library, symbol)
                else:
                    raise ValueError("Unterminated import table")
            else:
                raise ValueError("Unterminated import descriptor list")
        self.funcs = []
        unwind_rva, unwind_size = self.directory(3)
        if unwind_size % 12:
            raise ValueError("Misaligned runtime-function table")
        for index in range(unwind_size // 12):
            a, b, u = struct.unpack("<III", self.readr(unwind_rva + index * 12, 12))
            self.funcs.append((self.base + a, self.base + b, u))

    def raw(self, offset: int, count: int) -> bytes:
        if offset < 0 or count < 0 or offset + count > len(self.data):
            raise ValueError(f"Out-of-file read at {offset:#x}, length {count}")
        return self.data[offset:offset + count]

    def unpack(self, fmt: str, offset: int) -> tuple:
        return struct.unpack(fmt, self.raw(offset, struct.calcsize(fmt)))

    def directory(self, index: int) -> tuple[int, int]:
        return self.unpack("<II", self.opt + 112 + index * 8)

    def off(self, rva: int, count: int = 1) -> int:
        if 0 <= rva and rva + count <= self.header_size:
            return rva
        for section in self.sections:
            if section["va"] <= rva and rva + count <= section["va"] + section["rs"]:
                return section["raw"] + rva - section["va"]
        raise ValueError(f"RVA {rva:#x} is not backed by {count} file bytes")

    def readr(self, rva: int, count: int) -> bytes:
        return self.raw(self.off(rva, count), count)

    def u64r(self, rva: int) -> int:
        return struct.unpack("<Q", self.readr(rva, 8))[0]

    def stringr(self, rva: int) -> str:
        start = self.off(rva)
        end = self.data.find(b"\0", start, min(len(self.data), start + 4096))
        if end < 0:
            raise ValueError("Unterminated import name")
        return self.data[start:end].decode("ascii", "strict")

    def mapped(self) -> bytes:
        result = bytearray(self.image_size)
        result[:self.header_size] = self.raw(0, self.header_size)
        for section in self.sections:
            result[section["va"]:section["va"] + section["rs"]] = self.raw(section["raw"], section["rs"])
        return bytes(result)


def validate(pe: PE, manifest: dict, contracts: dict) -> int:
    checks = 0

    def check(condition: bool, message: str) -> None:
        nonlocal checks
        checks += 1
        if not condition:
            raise ValueError(message)

    digest = hashlib.sha256(pe.data).hexdigest()
    check(digest == manifest["exe_sha256"], f"Unsupported EXE SHA256: {digest}")
    for field in ("machine", "timestamp", "image_size"):
        check(getattr(pe, field) == manifest[field], f"PE {field} differs")
    intervals = []
    for hook in manifest["hooks"]:
        prefix = bytes.fromhex(hook["prefix"])
        check(len(prefix) == hook["length"] and 14 <= len(prefix) <= 32, "Invalid hook size")
        check(pe.readr(hook["rva"], len(prefix)) == prefix, f"Wrong prologue: {hook['name']}")
        function = next((f for f in pe.funcs if f[0] == pe.base + hook["rva"]), None)
        check(function is not None and function[2] == hook["original_unwind_rva"], "Wrong function/unwind address")
        cursor = 0
        for instruction in hook["instructions"]:
            check(instruction["offset"] == cursor, "Non-contiguous decoded instruction")
            body = bytes.fromhex(instruction["bytes"])
            check(prefix[cursor:cursor + len(body)] == body, "Instruction bytes differ")
            cursor += len(body)
        check(cursor == len(prefix), "Hook cuts an instruction")
        intervals.append((hook["rva"], hook["rva"] + len(prefix)))
        for relocation in hook["relocations"]:
            location = relocation["offset"]
            end = relocation["instruction_end"]
            check(0 <= location and location + 4 <= end <= len(prefix), "Invalid relocation extent")
            original_disp = struct.unpack_from("<i", prefix, location)[0]
            check(hook["rva"] + end + original_disp == relocation["target_rva"], "Original relative destination differs")
            # Representative ASLR bases and both sides of the allocator's range.
            for base in (0x140000000, 0x7FF600000000):
                for delta in (-0x50000000, -0x10000, 0x1000000, 0x50000000):
                    slot = base + delta
                    target = base + relocation["target_rva"]
                    displacement = target - (slot + end)
                    check(-(1 << 31) <= displacement < (1 << 31), "Relocation exceeds int32")
                    packed = struct.pack("<i", displacement)
                    check(slot + end + struct.unpack("<i", packed)[0] == target, "Relocation round trip failed")
        uw = bytes.fromhex(hook["unwind"])
        check(len(uw) >= 4 and uw[0] == 1 and uw[1] <= len(prefix), "Invalid trampoline unwind header")
        count = uw[2]
        check(4 + count * 2 <= len(uw) and len(uw) % 4 == 0, "Invalid unwind slot count")
        i = 0
        previous = 256
        while i < count:
            code_offset, code = uw[4 + i * 2:6 + i * 2]
            operation, info = code & 15, code >> 4
            check(code_offset <= previous and code_offset <= len(prefix), "Invalid unwind code offset/order")
            previous = code_offset
            slots = {0: 1, 2: 1, 3: 1, 4: 2, 5: 3, 8: 2, 9: 3, 10: 1}.get(operation)
            if operation == 1:
                slots = 2 if info == 0 else 3
            check(slots is not None and i + slots <= count, "Invalid unwind operation")
            i += slots
    intervals.sort()
    for earlier, later in zip(intervals, intervals[1:]):
        check(earlier[1] <= later[0], "Overlapping hook targets")
    for item in contracts["imports"]:
        actual = pe.imports.get(pe.base + item["rva"])
        check(actual == (item["dll"], item["symbol"]), f"IAT contract differs: {item['field']}")
    for item in contracts["virtual_slots"]:
        check(pe.u64r(item["table_rva"] + item["slot"]) == pe.base + item["target_rva"],
              f"Virtual slot differs: {item['name']}")
    for interface in contracts.get("secondary_interfaces", []):
        table = interface["vtable_rva"]
        locator = pe.u64r(table - 8) - pe.base
        signature, offset = struct.unpack("<II", pe.readr(locator, 8))
        check(signature == 1, "Expected x64 RTTI complete object locator")
        check(offset == interface["offset"], "Secondary interface receiver offset mismatch")
    return checks


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path, nargs="?", default=DEFAULT_EXE)
    parser.add_argument("--mapped-image", type=Path, help="Optional LOCAL test image output; not a playable EXE")
    args = parser.parse_args(argv)
    try:
        manifest = json.loads((ROOT / "verification/hook_manifest.json").read_text())
        contracts = json.loads((ROOT / "verification/abi_contracts.json").read_text())
        pe = PE(args.executable)
        checks = validate(pe, manifest, contracts)
        print(f"PASS: {checks} executable identity, hook, relocation, unwind and ABI checks")
        print(f"SHA256: {hashlib.sha256(pe.data).hexdigest()}")
        print(f"Hooks: {len(manifest['hooks'])}; exact Cocos imports: {len(contracts['imports'])}")
        if args.mapped_image:
            if args.mapped_image.resolve() == args.executable.resolve():
                raise ValueError("Refusing to overwrite the input executable")
            if args.mapped_image.exists():
                raise ValueError("Mapped-image output already exists; choose a new filename")
            args.mapped_image.parent.mkdir(parents=True, exist_ok=True)
            with args.mapped_image.open("xb") as output:
                output.write(pe.mapped())
            print(f"Wrote developer test image: {args.mapped_image}")
        return 0
    except (OSError, ValueError, KeyError, struct.error) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
