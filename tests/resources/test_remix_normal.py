"""Verify Remix OTH decoding, BC5 XY output and preservation of authored mip levels."""
import runpy
import struct
import unittest
from pathlib import Path

try:
    codec = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/remix-normal.py'))
except ModuleNotFoundError as error:
    if error.name not in ('PIL', 'ispc_texcomp', 'numpy'):
        raise
    raise unittest.SkipTest('Install Pillow, ispc_texcomp and numpy for Remix normal tests') from error

np = codec['np']


def fixture():
    data = codec['header'](8, 4, 4)
    # +X, +Y, -X, -Y, then a near-flat tail. The top mip has two blocks.
    for a, b in [(255, 255), (255, 0), (0, 0), (0, 255), (128, 128)]:
        data += bytes([a]) + bytes(7) + bytes([b]) + bytes(7)
    return data


class NormalTests(unittest.TestCase):
    def test_hemisphere_axes_and_diagonals(self):
        src = np.array([[255, 255], [255, 0], [0, 0], [0, 255], [191.25, 127.5], [127.5, 127.5]])
        actual = codec['decode'](src, True)
        expected = [[1, 0, 0], [0, 1, 0], [-1, 0, 0], [0, -1, 0],
                    np.array([1, 1, 2])/np.sqrt(6), [0, 0, 1]]
        np.testing.assert_allclose(actual, expected, atol=1e-6)

    def test_all_unorm8_pairs_against_integer_hemisphere(self):
        # Independent byte-domain reference. abs(x)+abs(y) equals the
        # larger absolute encoded coordinate, including at grazing angles.
        r, g = np.indices((256, 256), dtype=np.int32)
        encoded = np.stack((r, g), axis=-1).astype(np.uint8)
        xyz = np.stack((r+g-255, r-g, 255-np.maximum(abs(2*r-255), abs(2*g-255))), axis=-1)
        expected = xyz / np.linalg.norm(xyz, axis=-1, keepdims=True)
        actual = codec['decode'](encoded, True)
        np.testing.assert_allclose(actual, expected, atol=3e-7)
        self.assertGreaterEqual(actual[..., 2].min(), 0)
        self.assertTrue(np.all(actual[r > g, 1] > 0))
        self.assertTrue(np.all(actual[r < g, 1] < 0))

    def test_xy_rounding_outside_unit_disk_clamps_to_horizon(self):
        # Direct BC5 XY can overshoot after compression. Like the shader,
        # project back onto the horizon instead of producing a negative Z.
        encoded = np.array([[255, 255], [0, 255], [255, 128], [128, 0]], dtype=np.uint8)
        actual = codec['decode'](encoded, False)
        self.assertTrue(np.isfinite(actual).all())
        np.testing.assert_array_equal(actual[:, 2], 0)
        np.testing.assert_allclose(np.linalg.norm(actual, axis=-1), 1, atol=1e-6)
        np.testing.assert_allclose(actual[0, :2], 1/np.sqrt(2), atol=1e-6)
        self.assertLess(actual[3, 1], 0)

    def test_rectangular_mips_reencoded_as_xy(self):
        src = fixture()
        result, errors = codec['convert'](src)
        self.assertEqual(len(errors), 4)
        self.assertLess(max(errors), 1.)
        self.assertEqual(result[:148], src[:148])
        self.assertEqual(len(result), len(src))
        for i, expected in enumerate([(255, 128), (128, 255), (0, 128), (128, 0), (128, 128)]):
            block = result[148+i*16:164+i*16]
            pixel = codec['unpack'](block, 4, 4)[0, 0, :2]
            np.testing.assert_allclose(pixel, expected, atol=1)

    def test_reject_malformed_or_other_encodings(self):
        good = fixture()
        for data in (good[:-1], good+b'x'):
            with self.assertRaises(ValueError):
                codec['convert'](data)
        for offset, value in [(12, 7), (24, 2), (28, 3), (112, 512), (128, 80), (136, 4), (140, 2)]:
            bad = good.copy()
            struct.pack_into('<I', bad, offset, value)
            with self.assertRaises(ValueError):
                codec['convert'](bad)


if __name__ == '__main__':
    unittest.main()
