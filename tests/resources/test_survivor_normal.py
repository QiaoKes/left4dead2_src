"""Synthetic constant-color DXT5 blocks. No game assets required."""
import io
import runpy
import struct
import unittest
from pathlib import Path

try:
    codec = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/survivor-normal.py'))
except ModuleNotFoundError as error:
    if error.name not in ('PIL', 'ispc_texcomp', 'numpy', 'xxhash'):
        raise
    raise unittest.SkipTest('Install the survivor normal codec dependencies') from error


def block(red, green, blue, alpha):
    return bytes([alpha])+bytes(7)+struct.pack('<H', (red << 11) | (green << 5) | blue)+bytes(6)


class SurvivorNormalTests(unittest.TestCase):
    def test_positive_and_negative_axes_including_sub_block_tails(self):
        for size in (1, 2, 4, 8):
            for r, g in ((8, 32), (23, 32), (16, 16), (16, 47)):
                data = block(r, g, 31, 0) * (max(size, 4)//4)**2
                result, error = codec['convert_level'](data, size)
                self.assertEqual(len(result), len(data))
                self.assertLess(error, .1)
                header = codec['CODEC']['header'](size, 83, 1)
                with codec['Image'].open(io.BytesIO(header + result)) as decoded:
                    for x, y, *_ in codec['np'].asarray(decoded).reshape(size*size, -1).astype(int):
                        self.assertAlmostEqual(x, r*255/31, delta=1)
                        self.assertAlmostEqual(y, g*255/63, delta=1)

    def test_legacy_blue_and_phong_mask_are_not_normal_channels(self):
        for size in (1, 2, 4):
            convert = codec['convert_level']
            self.assertEqual(convert(block(12, 42, 31, 255), size),
                             convert(block(12, 42, 0, 0), size))

    def test_rejects_unreviewed_data_and_inconsistent_lengths(self):
        for source, crc in ((bytes(5592672), '5469493a'), (b'', '5469493a'), (b'', 'ffffffff')):
            with self.assertRaises(ValueError):
                codec['convert'](source, crc)
        for size, n in ((3, 16), (4, 15), (8, 16), (1, 32), (4096, 16)):
            with self.assertRaises(ValueError):
                codec['convert_level'](bytes(n), size)


if __name__ == '__main__':
    unittest.main()
