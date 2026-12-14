import json
from pathlib import Path
import runpy
import struct
import tempfile
import unittest

LAB = Path(__file__).resolve().parent
tool = runpy.run_path(str(LAB.parents[1] / 'scripts/renderlab.py'))


class RenderLabTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.out = Path(temp.name)
        self.cases = tool['load_cases'](LAB / 'cases.json')

    def test_invalid_manifest(self):
        for change in (dict(name='../escape'), dict(tolerance=float('nan')),
                       dict(regions={'miss': [0, 0, 63, 64]})):
            spec = json.loads((LAB / 'cases.json').read_text())
            spec['cases'][0].update(change)
            path = self.out / 'cases.json'
            path.write_text(json.dumps(spec))
            with self.assertRaises(ValueError):
                tool['load_cases'](path)

    def test_detects_single_alpha_error_in_rough_region(self):
        case = next(c for c in self.cases if c['name'] == 'ssr_delta')
        pixels = [tool['reference'](case['name'], i % 64, i // 64) for i in range(4096)]
        self.assertTrue(tool['compare'](case, pixels, self.out)['passed'])
        pixels[-1] = (0, 0, 0, 1)
        result = tool['compare'](case, pixels, self.out)
        self.assertFalse(result['passed'])
        self.assertEqual(result['regions']['rough']['failed_pixels'], 1)
        self.assertEqual(result['regions']['reflective']['maximum'], 0)

    def test_transition_blend_cannot_change_cutout_coverage(self):
        case = next(c for c in self.cases if c['name'] == 'world_transition')
        pixels = [tool['reference'](case['name'], i % 64, i // 64) for i in range(4096)]
        self.assertTrue(tool['compare'](case, pixels, self.out)['passed'])
        w, mask, coverage, alpha = pixels[-1]
        pixels[-1] = w, mask, .5, alpha
        result = tool['compare'](case, pixels, self.out)
        self.assertFalse(result['passed'])
        self.assertEqual(result['regions']['masked']['failed_pixels'], 1)
        self.assertEqual(result['regions']['displacement']['failed_pixels'], 0)

    def test_rejects_partial_or_nonfinite_readback(self):
        for data in (b'', struct.pack('<f', float('inf')) + bytes(len(self.cases)*64*64*16-4)):
            with self.assertRaises(ValueError):
                tool['evaluate'](data, self.cases, self.out)
