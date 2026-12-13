"""Synthetic DXT blocks for the offline reflection-mask inventory."""
import runpy
import struct
import unittest
from pathlib import Path

measure = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/remix-masks.py'))['measure']


def vtf(fmt, payload):
    header = bytearray(80)
    struct.pack_into('<4sIIIHHIH', header, 0, b'VTF\0', 7, 2, 80, 4, 4, 0, 1)
    struct.pack_into('<IBIBBH', header, 52, fmt, 1, 0xffffffff, 0, 0, 1)
    return bytes(header) + payload


class MaskTests(unittest.TestCase):
    def test_rgb_and_alpha_are_distinct(self):
        rgb = struct.pack('<HHI', 0xffff, 0, 0x55555555)
        image = vtf(15, bytes([255, 0])+b'\x01'+bytes(5)+rgb)
        self.assertEqual(measure(image, False)['colors'], 1)
        self.assertEqual(measure(image, True)['colors'], 2)
        self.assertEqual(measure(image, True)['extrema'], (0, 255))
        self.assertEqual(measure(vtf(13, rgb), False)['colors'], 1)

    def test_bad_header_and_incomplete_blocks(self):
        for data in [bytes(128), vtf(13, bytes(7)), vtf(15, bytes(15)), vtf(14, bytes(16))]:
            with self.assertRaises(ValueError):
                measure(data, False)


if __name__ == '__main__':
    unittest.main()
