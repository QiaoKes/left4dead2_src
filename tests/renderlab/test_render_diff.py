import runpy
import struct
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

compare = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/render-diff.py'))['compare']


class RenderDiff(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.a, self.b = (Path(temp.name) / name for name in ('a.dds', 'b.dds'))

    def dds(self, path, fmt, payload):
        header = bytearray(148)
        struct.pack_into('<4sIIII', header, 0, b'DDS ', 124, 0, 1, 1)
        struct.pack_into('<4s', header, 84, b'DX10')
        struct.pack_into('<5I', header, 128, fmt, 3, 0, 1, 0)
        path.write_bytes(header + payload)

    def test_depth_stencil(self):
        self.dds(self.a, 45, struct.pack('<I', 0x01800000))
        self.dds(self.b, 45, struct.pack('<I', 0xff7fffff))
        frame = compare([self.a], [self.b])['frames'][0]
        self.assertEqual(frame['spatial']['maxAbs'], [1, 254])

    def test_independent_attachment_errors_and_embedded_previews(self):
        self.dds(self.a, 45, struct.pack('<I', 0x01800000))
        self.dds(self.b, 45, struct.pack('<I', 0x02800000))
        html = self.a.with_suffix('.html')
        result = compare([self.a, self.a], [self.a, self.b], html)
        self.assertEqual(result['firstDifference'], 1)
        planes = result['frames'][1]['planes']
        self.assertEqual(planes['depth']['spatial']['changedPixels'], 0)
        self.assertEqual(planes['stencil']['temporal']['maxAbs'], [1])
        text = html.read_text(encoding='utf8')
        self.assertEqual(text.count('data:image/png;base64,'), 6)
        self.assertIn('stencil ·', text)
        self.assertNotIn('depth ·', text)

    def test_temporal_signed_delta(self):
        self.dds(self.a, 10, struct.pack('<4e', 1, 0, 2, 1))
        self.dds(self.b, 10, struct.pack('<4e', 4, 0, 1, 1))
        self.assertTrue(compare([self.a], [self.a])['identical'])
        frames = compare([self.a, self.b], [self.b, self.a])['frames']
        self.assertEqual(frames[1]['temporal']['maxAbs'], [6, 0, 2, 0])

    def test_partial_tiles(self):
        pixels = np.zeros((65, 129, 3), dtype=np.uint8)
        left, right = self.a.with_suffix('.png'), self.b.with_suffix('.png')
        Image.fromarray(pixels).save(left)
        pixels[64, 128, 2] = 230
        Image.fromarray(pixels).save(right)
        stats = compare([left], [right])['frames'][0]['spatial']
        self.assertEqual(stats['changedPixels'], 1)
        self.assertEqual(stats['worstTileXY'], [128, 64])
        self.assertEqual(stats['worstTileMean'], 230)

    def test_reject_invalid(self):
        self.dds(self.a, 41, struct.pack('<f', 1))
        self.dds(self.b, 41, struct.pack('<f', float('nan')))
        for l, r in (([], []), ([self.a], []), ([self.a], [self.b])):
            with self.assertRaises(ValueError):
                compare(l, r)
        self.dds(self.b, 40, struct.pack('<f', 1))
        with self.assertRaises(ValueError):
            compare([self.a], [self.b])
        self.dds(self.b, 41, b'')
        with self.assertRaises(ValueError):
            compare([self.a], [self.b])


if __name__ == '__main__':
    unittest.main()
