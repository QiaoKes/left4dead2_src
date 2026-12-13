"""Small DXT5 fixtures for the stock C1 SSBump conversion."""
import runpy
import unittest
from pathlib import Path

try:
    codec = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/c1-tile-normal.py'))
except ModuleNotFoundError as error:
    if error.name not in ('PIL', 'ispc_texcomp', 'numpy', 'xxhash'):
        raise
    raise unittest.SkipTest('Install the C1 tile codec dependencies') from error

np = codec['np']


class TileNormalTests(unittest.TestCase):
    def test_rgb_basis_and_normalization(self):
        rgb = np.array([[1, 1, 1], [255, 0, 0], [0, 127, 0], [0, 0, 64]])
        expected = [[0, 0, 1], [np.sqrt(2/3), 0, 1/np.sqrt(3)],
                    [-1/np.sqrt(6), 1/np.sqrt(2), 1/np.sqrt(3)],
                    [-1/np.sqrt(6), -1/np.sqrt(2), 1/np.sqrt(3)]]
        np.testing.assert_allclose(codec['directions'](rgb), expected, atol=1e-6)
        with self.assertRaises(ValueError):
            codec['directions'](np.zeros((1, 3)))

    def test_alpha_is_not_used_as_a_normal_or_roughness(self):
        def level(alpha, n):
            block = bytes([alpha])+bytes(7)+b'\xff\xff'+bytes(6)
            return codec['convert_level'](block, n)
        for n in (1, 2, 4):
            white, stats = level(255, n)
            black, dark = level(0, n)
            self.assertEqual(white, black)
            self.assertEqual(len(white), 16)
            self.assertEqual(stats['alphaRange'], [255, 255])
            self.assertEqual(dark['alphaRange'], [0, 0])
            self.assertLess(stats['rmsDegrees'], .4)

    def test_reject_unreviewed_or_incomplete_data(self):
        for data in (b'', bytes(349784), bytes(349785)):
            with self.assertRaises(ValueError):
                codec['convert'](data)
        for size, n in ((15, 4), (32, 4), (16, 3), (16, 8)):
            with self.assertRaises(ValueError):
                codec['convert_level'](bytes(size), n)


if __name__ == '__main__':
    unittest.main()
