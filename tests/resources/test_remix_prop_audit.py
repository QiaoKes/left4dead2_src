"""Geometry of the archived shelf and ashtray measurements."""
import runpy
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

MOD = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/remix-prop-audit.py'))


class PropAuditTests(unittest.TestCase):
    def test_strips_follow_rows_and_preserve_rgb(self):
        image = Image.new('RGB', (1280, 720))
        image.putpixel((7, 3), (100, 12, 24))
        image.putpixel((5, 4), (0, 8, 16))
        image.putpixel((8, 4), (255, 255, 255))
        self.assertEqual(MOD['band'](image, np.array([6, 5]), np.array([3, 4]), 2), [25, 5, 10])

    def test_no_wrapping_or_partial_strips(self):
        image = Image.new('L', (1280, 720))
        for x, y, width in [(-1, 0, 2), (1279, 0, 2), (0, -1, 1), (0, 720, 1), (0, 0, 0)]:
            with self.assertRaises(ValueError):
                MOD['band'](image, np.array([x]), np.array([y]), width)
        with self.assertRaises(ValueError):
            MOD['texture'](b'not a VTF')


if __name__ == '__main__':
    unittest.main()
