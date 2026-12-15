"""Independent checks for the narrowly scoped sRGB glyph reference."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'scripts'))
import font_reference as font


class FontTests(unittest.TestCase):
    quad = [(x, y, 0, 0, 0, 255, 255, x, y) for x, y in ((0, 0), (1, 0), (1, 1), (0, 1))]

    def test_linear_light_blend_and_quantization(self):
        image = np.zeros((1, 1, 3), np.uint8)
        texture = np.array([[[255, 255, 255, 128]]], np.uint8)
        font.composite(image, texture, self.quad)
        self.assertEqual(image.tolist(), [[[188, 0, 0]]])
        font.composite(image, texture, self.quad)
        self.assertEqual(image.tolist(), [[[225, 0, 0]]])

    def test_unsupported_quad(self):
        image = np.zeros((1, 1, 3), np.uint8)
        for bad in (self.quad[::-1], [self.quad[0], self.quad[2], *self.quad[2:]]):
            with self.assertRaisesRegex(ValueError, 'unsupported font quad'):
                font.composite(image, None, bad)

    def test_no_worse_is_independent_of_peak_limit(self):
        exact = np.zeros((1, 1, 3), np.uint8)
        worse = font.errors(exact, exact+1, exact)
        self.assertTrue(worse['withinOne'])
        self.assertFalse(worse['noWorse'])
        over = font.errors(exact+4, exact+2, exact)
        self.assertTrue(over['noWorse'])
        self.assertFalse(over['withinOne'])
        self.assertEqual(over['raw']['disputed'], 6)

    def test_refuses_wrong_source(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            trace = folder/'trace.jsonl'
            trace.write_bytes(b'invalid')
            (folder/'report.json').write_text(json.dumps({'sources': {str(trace): '0'*64}}))
            with self.assertRaisesRegex(ValueError, 'trace SHA256 mismatch'):
                font.evaluate(trace, folder)


if __name__ == '__main__':
    unittest.main()
