from pathlib import Path
import importlib.util
import plistlib
import random
import struct
import tempfile
import unittest
import zlib

TOOL = Path(__file__).resolve().parents[1] / "tools" / "atlas_assets.py"
spec = importlib.util.spec_from_file_location("atlas_assets", TOOL)
a = importlib.util.module_from_spec(spec)
spec.loader.exec_module(a)


def chunk(name, data):
    return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data) & 0xffffffff)


def encode_rgba(width, height, pixels, filter_type):
    stream = bytearray()
    previous = bytes(width * 4)
    for y in range(height):
        row = pixels[y * width * 4:(y + 1) * width * 4]
        stream.append(filter_type)
        for i, value in enumerate(row):
            left = row[i - 4] if i >= 4 else 0
            up = previous[i]
            corner = previous[i - 4] if i >= 4 else 0
            predictor = (0, left, up, (left + up) // 2, a.paeth(left, up, corner))[filter_type]
            stream.append((value - predictor) & 255)
        previous = row
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(stream)) + chunk(b"IEND", b"")


class AtlasTests(unittest.TestCase):
    def test_all_png_filters(self):
        r = random.Random(100)
        pixels = bytes(r.randrange(256) if i % 4 != 3 else 255 for i in range(17 * 19 * 4))
        with tempfile.TemporaryDirectory() as t:
            path = Path(t) / "x.png"
            for f in range(5):
                path.write_bytes(encode_rgba(17, 19, pixels, f))
                png = a.read_png(path)
                self.assertEqual(a.crop_rgba(png, (0, 0, 17, 19)), pixels)
                expected = b"".join(pixels[(y * 17 + 3) * 4:(y * 17 + 9) * 4] for y in range(8, 15))
                self.assertEqual(a.crop_rgba(png, (3, 8, 6, 7)), expected)

    def test_transparent_rgb_normalized(self):
        with tempfile.TemporaryDirectory() as t:
            path = Path(t) / "x.png"
            path.write_bytes(encode_rgba(1, 1, bytes([255, 0, 0, 0]), 0))
            self.assertEqual(a.crop_rgba(a.read_png(path), (0, 0, 1, 1)), bytes(4))

    def test_png_crc_failure(self):
        with tempfile.TemporaryDirectory() as t:
            path = Path(t) / "x.png"
            content = bytearray(encode_rgba(1, 1, bytes([255, 0, 0, 255]), 0))
            content[20] ^= 1
            path.write_bytes(content)
            with self.assertRaises(ValueError):
                a.read_png(path)

    def test_rectangles(self):
        self.assertEqual(a.rectangle({"width": 512, "height": 965}, 32, "bottom-left"), (0, 933, 32, 32))
        self.assertEqual(a.rectangle({"width": 1024, "height": 1930}, 62, "bottom-left"), (0, 1868, 62, 62))
        self.assertEqual(a.rectangle({"width": 2048, "height": 3860}, 122, "top-right"), (1926, 0, 122, 122))

    def test_plist_preserves_existing_frames(self):
        original = {"frames": {"ordinary.png": {"textureRect": "{{4,8},{20,30}}", "textureRotated": True}}, "metadata": {"format": 3, "textureFileName": "old.png", "size": "{512,965}", "pixelFormat": "RGBA8888"}}
        existing = plistlib.dumps(original["frames"]["ordinary.png"])
        result = a.updated_plist(original, {"width": 512, "height": 1000}, (0, 968, 32, 32), "GJ_GameSheet02.png")
        self.assertEqual(plistlib.dumps(result["frames"]["ordinary.png"]), existing)
        self.assertEqual(result["frames"]["NeverExist.png"]["textureRect"], "{{0,968},{32,32}}")
        self.assertFalse(result["frames"]["NeverExist.png"]["textureRotated"])
        self.assertEqual(result["metadata"]["size"], "{512,1000}")
        before = plistlib.dumps(result)
        self.assertEqual(plistlib.dumps(a.updated_plist(result, {"width": 512, "height": 1000}, (0, 968, 32, 32), "GJ_GameSheet02.png")), before)

    def test_unknown_format_is_not_guessed(self):
        with self.assertRaises(ValueError):
            a.updated_plist({"metadata": {"format": 1}}, {"width": 1, "height": 1}, (0, 0, 1, 1), "a.png")

    def test_both_marker_layouts(self):
        fixtures = [
            ("", (512, 997), (0, 965, 32, 32), (32, 965, 32, 32)),
            ("-hd", (1022, 1753), (0, 1691, 62, 62), (62, 1691, 62, 62)),
            ("-uhd", (3502, 1911), (3380, 0, 122, 122), (3380, 122, 122, 122)),
            ("-uhd", (2048, 1117), (1977, 0, 71, 71), (1977, 71, 71, 71)),
        ]
        for suffix, (w, h), red, orange in fixtures:
            png = {"width": w, "height": h}
            self.assertEqual(a.marker_rectangle(png, suffix, "NeverExist"), red)
            self.assertEqual(a.marker_rectangle(png, suffix, "MaybeExist"), orange)

    def test_two_frames_and_idempotence(self):
        for fmt in (2, 3):
            ordinary = {"frame": "{{1,2},{3,4}}", "sourceColorRect": "{{0,0},{3,4}}"} if fmt == 2 else {"textureRect": "{{1,2},{3,4}}"}
            data = {"metadata": {"format": fmt}, "frames": {"ordinary.png": ordinary.copy()}}
            png = {"width": 512, "height": 997}
            for state in ("NeverExist", "MaybeExist"):
                a.updated_plist(data, png, a.marker_rectangle(png, "", state), "GJ_GameSheet02.png", state)
            self.assertEqual(data["frames"]["ordinary.png"], ordinary)
            self.assertEqual(set(data["frames"]), {"ordinary.png", "NeverExist.png", "MaybeExist.png"})
            first = plistlib.dumps(data)
            for state in ("NeverExist", "MaybeExist"):
                a.updated_plist(data, png, a.marker_rectangle(png, "", state), "GJ_GameSheet02.png", state)
            self.assertEqual(plistlib.dumps(data), first)

    def test_invalid_box_rejected(self):
        for box in ((-1, 0, 32, 32), (490, 0, 32, 32), (0, 980, 32, 32), (0, 0, 0, 0), (0, 0, 32, 31)):
            with self.assertRaises(ValueError):
                a.updated_plist({"metadata": {"format": 3}, "frames": {}}, {"width": 512, "height": 997}, box, "x.png", "MaybeExist")

    def test_atomic_write(self):
        with tempfile.TemporaryDirectory() as t:
            p = Path(t) / "a.txt"
            p.write_bytes(b"old")
            a.atomic_write(p, b"new")
            self.assertEqual(p.read_bytes(), b"new")
            self.assertEqual(list(Path(t).iterdir()), [p])


if __name__ == "__main__":
    unittest.main(verbosity=2)
