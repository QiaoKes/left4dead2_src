"""Small DXT5 fixtures for the stock C1 SSBump conversion."""
import hashlib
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

    def test_reflection_mask_layout_and_tail_mips(self):
        def decode(a, b, indices, n):
            selectors = sum(value << (3*i) for i, value in enumerate(indices))
            block = bytes([a, b]) + selectors.to_bytes(6, 'little') + b'\xff\xff' + bytes(6)
            normal, stats = codec['convert_level'](block, n)
            return normal, stats['reflectionMask']

        # Exact interpolation in both BC3 modes. Tail mips crop a 4x4 block.
        for a, b, palette in ((210, 0, [210, 0, 180, 150, 120, 90, 60, 30]),
                              (20, 220, [20, 220, 60, 100, 140, 180, 0, 255])):
            for n in (1, 2, 4):
                _, mask = decode(a, b, list(range(8))*2, n)
                pixels = bytes(palette[(4*y+x) % 8] for y in range(n) for x in range(n))
                self.assertEqual(mask['alphaSha256'], hashlib.sha256(pixels).hexdigest())
                self.assertEqual(mask['distinctAlpha'], len(set(pixels)))
                self.assertEqual(mask['zeroTexels'], pixels.count(0))
                self.assertEqual(mask['opaqueTexels'], pixels.count(255))

        xy, stripes = decode(255, 0, [0, 1]*8, 4)
        yx, halves = decode(255, 0, [0]*8 + [1]*8, 4)
        self.assertEqual(xy, yx)
        self.assertNotEqual(stripes['alphaSha256'], halves['alphaSha256'])
        for mask in (stripes, halves):
            self.assertEqual(mask['mean'], .0625)
            self.assertEqual(mask['constantRms'], .0625)

    def test_reject_unreviewed_or_incomplete_data(self):
        for data in (b'', bytes(349784), bytes(349785)):
            with self.assertRaises(ValueError):
                codec['convert'](data)
        for size, n in ((15, 4), (32, 4), (16, 3), (16, 8)):
            with self.assertRaises(ValueError):
                codec['convert_level'](bytes(size), n)


if __name__ == '__main__':
    unittest.main()
