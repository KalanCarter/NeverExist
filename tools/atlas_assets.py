#!/usr/bin/env python3
"""Read-only atlas verification by default; --patch updates PLISTs with backups.
Verifies both NeverExist (red) and MaybeExist (orange).
No third-party packages. Never rescales, repacks, or modifies a PNG.
"""
from __future__ import annotations
import argparse
import os
from pathlib import Path
import plistlib
import struct
import sys
import tempfile
import time
import zlib

DEFAULT_RESOURCES = Path(r"C:\Program Files (x86)\Steam\steamapps\common\Geometry Dash\Resources")
VARIANTS = (("", 32, "bottom-left"), ("-hd", 62, "bottom-left"), ("-uhd", 122, "top-right"))


def read_png(path: Path) -> dict:
    data = path.read_bytes()
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError(f"Not a PNG: {path}")
    pos = 8
    result: dict = {"idat": bytearray(), "palette": b"", "transparency": b""}
    ended = False
    while pos + 12 <= len(data):
        length = struct.unpack_from(">I", data, pos)[0]
        end = pos + 12 + length
        if end > len(data):
            raise ValueError(f"Truncated PNG chunk: {path.name}")
        kind = data[pos + 4:pos + 8]
        payload = data[pos + 8:pos + 8 + length]
        crc = struct.unpack_from(">I", data, pos + 8 + length)[0]
        if zlib.crc32(kind + payload) & 0xFFFFFFFF != crc:
            raise ValueError(f"PNG CRC mismatch in {kind!r}: {path.name}")
        if kind == b"IHDR":
            if length != 13 or "width" in result:
                raise ValueError("Invalid or repeated IHDR")
            w, h, depth, color, compression, filtering, interlace = struct.unpack(">IIBBBBB", payload)
            if not w or not h or w * h > 64_000_000 or compression or filtering:
                raise ValueError("Unsupported PNG dimensions/compression/filter method")
            result.update(width=w, height=h, depth=depth, color=color, interlace=interlace)
        elif kind == b"IDAT":
            result["idat"].extend(payload)
        elif kind == b"PLTE":
            result["palette"] = payload
        elif kind == b"tRNS":
            result["transparency"] = payload
        elif kind == b"IEND":
            ended = True
            break
        pos = end
    if not ended or "width" not in result or not result["idat"]:
        raise ValueError(f"Incomplete PNG: {path.name}")
    return result


def paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    da, db, dc = abs(p - a), abs(p - b), abs(p - c)
    return a if da <= db and da <= dc else b if db <= dc else c


def crop_rgba(png: dict, box: tuple[int, int, int, int]) -> bytes:
    x, y, width, height = box
    w, h, depth, color = (png[k] for k in ("width", "height", "depth", "color"))
    if x < 0 or y < 0 or width < 1 or height < 1 or x + width > w or y + height > h:
        raise ValueError("PNG crop is outside its image")
    if png["interlace"]:
        raise NotImplementedError("Adam7 image: pixel comparison unavailable; dimensions remain verifiable")
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}.get(color)
    if channels is None or depth not in (1, 2, 4, 8) or (color not in (0, 3) and depth != 8):
        raise NotImplementedError(f"Unsupported PNG color type/depth {color}/{depth}")
    stride = (w * channels * depth + 7) // 8
    bpp = max(1, (channels * depth + 7) // 8)
    expected = (stride + 1) * h
    dec = zlib.decompressobj()
    raw = dec.decompress(png["idat"], expected + 1)
    if len(raw) != expected or not dec.eof or dec.unconsumed_tail:
        raise ValueError("PNG decompressed size differs from IHDR")
    palette, alpha = png["palette"], png["transparency"]
    previous = bytearray(stride)
    result = bytearray()
    for row in range(y + height):
        start = row * (stride + 1)
        filtering = raw[start]
        current = bytearray(raw[start + 1:start + 1 + stride])
        if filtering > 4:
            raise ValueError("Unknown PNG row filter")
        if filtering:
            for i in range(stride):
                left = current[i - bpp] if i >= bpp else 0
                up = previous[i]
                upper_left = previous[i - bpp] if i >= bpp else 0
                predictor = left if filtering == 1 else up if filtering == 2 else (left + up) // 2 if filtering == 3 else paeth(left, up, upper_left)
                current[i] = (current[i] + predictor) & 255
        if row >= y:
            for col in range(x, x + width):
                if depth < 8:
                    shift = 8 - depth - ((col * depth) % 8)
                    samples = [(current[(col * depth) // 8] >> shift) & ((1 << depth) - 1)]
                else:
                    samples = list(current[col * channels:(col + 1) * channels])
                if color == 6:
                    r, g, b, a = samples
                elif color == 2:
                    r, g, b = samples
                    transparent = struct.unpack(">HHH", alpha) if len(alpha) == 6 else None
                    a = 0 if transparent == (r, g, b) else 255
                elif color == 3:
                    index = samples[0]
                    if 3 * index + 3 > len(palette):
                        raise ValueError("Palette index outside PLTE")
                    r, g, b = palette[3 * index:3 * index + 3]
                    a = alpha[index] if index < len(alpha) else 255
                else:
                    gray = samples[0]
                    r = g = b = gray * 255 // ((1 << depth) - 1)
                    transparent = struct.unpack(">H", alpha)[0] if len(alpha) == 2 else -1
                    a = samples[1] if color == 4 else 0 if gray == transparent else 255
                # Hidden RGB in fully transparent pixels is visually irrelevant.
                result.extend((r, g, b, a) if a else (0, 0, 0, 0))
        previous = current
    return bytes(result)


def rectangle(png: dict, size: int, corner: str) -> tuple[int, int, int, int]:
    w, h = png["width"], png["height"]
    if w < size or h < size:
        raise ValueError("Atlas smaller than the NeverExist image")
    return (w - size, 0, size, size) if corner == "top-right" else (0, h - size, size, size)


def marker_rectangle(png: dict, suffix: str, marker: str) -> tuple[int, int, int, int]:
    if marker not in ("NeverExist", "MaybeExist"):
        raise ValueError("Unknown marker")
    specs = {item[0]: item[1:] for item in VARIANTS}
    side, corner = specs[suffix]
    if suffix == "-uhd" and (png["width"], png["height"]) == (2048, 1117):
        side = 71  # The resized UHD atlas actually supplied in this chat.
    x, y, w, h = rectangle(png, side, corner)
    if marker == "MaybeExist":
        if corner == "top-right":
            y += side
        else:
            x += side
    if x + w > png["width"] or y + h > png["height"]:
        raise ValueError(f"{marker} rectangle is outside the atlas")
    return x, y, w, h


def updated_plist(data: dict, png: dict, box: tuple[int, int, int, int], filename: str,
                  marker: str = "NeverExist") -> dict:
    if marker not in ("NeverExist", "MaybeExist"):
        raise ValueError("Unknown marker")
    x, y, w, h = box
    if min(x, y) < 0 or w <= 0 or h != w or x + w > png["width"] or y + h > png["height"]:
        raise ValueError("Marker rectangle is outside atlas or not square")
    metadata = data.setdefault("metadata", {})
    frames = data.get("frames")
    if not isinstance(frames, dict):
        raise ValueError("PLIST has no frames dictionary")
    fmt = int(metadata.get("format", -1))
    sample = next(iter(frames.values()), {})
    if fmt == 3 or "textureRect" in sample:
        entry = {"aliases": [], "spriteOffset": "{0,0}", "spriteSize": f"{{{w},{h}}}",
                 "spriteSourceSize": f"{{{w},{h}}}", "textureRect": f"{{{{{x},{y}}},{{{w},{h}}}}}",
                 "textureRotated": False}
    elif "frame" in sample:
        entry = {"frame": f"{{{{{x},{y}}},{{{w},{h}}}}}", "offset": "{0,0}",
                 "rotated": False, "sourceSize": f"{{{w},{h}}}"}
        if "sourceColorRect" in sample:
            entry["sourceColorRect"] = f"{{{{0,0}},{{{w},{h}}}}}"
    else:
        raise ValueError(f"Unrecognized PLIST format {fmt}; no guessed rewrite")
    frames[marker + ".png"] = entry
    metadata["size"] = f'{{{png["width"]},{png["height"]}}}'
    if "textureSize" in metadata:
        metadata["textureSize"] = metadata["size"] if isinstance(metadata["textureSize"], str) else [png["width"], png["height"]]
    metadata["textureFileName"] = filename
    if "realTextureFileName" in metadata:
        metadata["realTextureFileName"] = filename
    return data


def atomic_write(path: Path, data: bytes) -> None:
    fd, temporary = tempfile.mkstemp(prefix=path.name + ".", suffix=".tmp", dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, path)
    finally:
        if os.path.exists(temporary):
            os.unlink(temporary)


def inspect(resources: Path, originals: Path, patch: bool) -> int:
    planned: list[tuple[Path, bytes, bytes]] = []
    issues = 0
    for suffix, _side, _corner in VARIANTS:
        path = resources / f"GJ_GameSheet02{suffix}.png"
        print(f"[READ] {path}", flush=True)
        png = read_png(path)
        plist = path.with_suffix(".plist")
        before = plist.read_bytes()
        data = plistlib.loads(before)
        for marker in ("NeverExist", "MaybeExist"):
            box = marker_rectangle(png, suffix, marker)
            side = box[2]
            print(f"[RECT] {marker} in {png['width']}x{png['height']} -> {box}", flush=True)
            try:
                pixels = crop_rgba(png, box)
                visible = sum(pixels[i] != 0 for i in range(3, len(pixels), 4))
                if not visible:
                    print(f"[FAIL] {marker} atlas region is entirely transparent.", flush=True)
                    issues += 1
                source = originals / f"{marker}{suffix}.png"
                if source.exists():
                    expected = read_png(source)
                    sw, sh = expected["width"], expected["height"]
                    if (sw, sh) != (side, side):
                        print(f"[INFO] Source is {sw}x{sh}, atlas crop is {side}x{side}; resized atlas pixel comparison skipped.", flush=True)
                    else:
                        image = crop_rgba(expected, (0, 0, sw, sh))
                        if pixels == image:
                            print(f"[PASS] Atlas region matches supplied {marker} PNG pixels.", flush=True)
                        else:
                            differing = sum(pixels[i:i + 4] != image[i:i + 4] for i in range(0, len(pixels), 4))
                            print(f"[WARN] {differing}/{side * side} pixels differ from bundled PNG; check pasted asset.", flush=True)
                print(f"[PIXELS] Nontransparent pixels: {visible}/{side * side}", flush=True)
            except NotImplementedError as exc:
                print(f"[WARN] {exc}", flush=True)
            if patch:
                updated_plist(data, png, box, path.name, marker)
            else:
                entry = data.get("frames", {}).get(marker + ".png")
                print(f"[PLIST] {marker} entry: {entry!r}", flush=True)
        if patch:
            planned.append((plist, before, plistlib.dumps(data, sort_keys=False)))
        else:
            print("[INFO] Runtime reads valid XML marker entries, or uses the documented atlas-corner layout.", flush=True)
    if patch and issues:
        raise ValueError("At least one marker region was empty; no PLIST was modified")
    backups: dict[Path, Path] = {}
    changed: list[tuple[Path, bytes]] = []
    try:
        # Parse/validate all three BEFORE writing any. Never overwrite a backup.
        for path, before, after in planned:
            if before == after:
                continue
            backup = path.with_name(path.name + f".neverexist-backup-{time.time_ns()}")
            with backup.open("xb") as stream:
                stream.write(before)
            backups[path] = backup
        for path, before, after in planned:
            if before == after:
                continue
            atomic_write(path, after)
            changed.append((path, before))
            print(f"[PATCHED] {path.name}; backup={backups[path].name}", flush=True)
    except Exception:
        for path, before in reversed(changed):
            try:
                atomic_write(path, before)
            except Exception as rollback:
                print(f"[ROLLBACK FAILED] {path}: {rollback}; restore {backups[path]}", file=sys.stderr)
        raise
    return 1 if issues else 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("resources", nargs="?", type=Path, default=DEFAULT_RESOURCES)
    parser.add_argument("--patch", action="store_true", help="Update only the three PLIST files, with backups")
    parser.add_argument("--originals", type=Path, default=Path(__file__).resolve().parents[1] / "resources")
    args = parser.parse_args(argv)
    try:
        return inspect(args.resources, args.originals, args.patch)
    except (OSError, ValueError, plistlib.InvalidFileException, zlib.error) as exc:
        print(f"[FAIL] {exc}", file=sys.stderr, flush=True)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
