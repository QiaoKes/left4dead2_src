"""Independent checks for the narrowly scoped sRGB glyph reference."""
import json
import struct
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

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

    def test_peak_probe_tracks_overlapping_quads_and_rounding(self):
        # Alpha values from two glyphs overlapping on the same menu pixel.
        vertices = b''.join(struct.pack('<3f4B2f', x+1, y, 0, 255, 255, 255, 80, (u+i)/2, v)
                            for i in range(2) for x, y, *_, u, v in self.quad)
        inputs = dict(vb=vertices.hex(), ib=struct.pack('<12H', 0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7).hex(),
                      rgba=bytes([255,255,255,41, 255,255,255,2]).hex())
        row = dict(draw=21, vertices=8, indices=12, inputs=inputs, textures={'0': ['__font_page_0', 2, 1]})
        with patch.object(font, 'validate_state'):
            reference = font.render([row], 2, 1)
            dx9, dx11 = reference.copy(), reference.copy()
            dx9[0, 1] += 1
            dx11[0, 1] += 2
            probe = font.peak_probe([row], dx9, dx11, reference)
        self.assertEqual(probe['xy'], [1, 0])
        self.assertEqual(probe['reference'], [64]*3)
        self.assertEqual(probe['dx11'], [66]*3)
        self.assertEqual([s['texelXY'] for s in probe['layers']], [[0, 0], [1, 0]])
        self.assertEqual([s['quantizedRGB'] for s in probe['layers']], [[63]*3, [64]*3])
        self.assertEqual([s['quad'] for s in probe['layers']], [0, 1])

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
