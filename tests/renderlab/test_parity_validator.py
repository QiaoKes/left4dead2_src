import argparse
import json
from pathlib import Path
import runpy
import tempfile
import unittest

from PIL import Image

validator = runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/parity_validator.py'))


class Validator(unittest.TestCase):
    def test_no_empty_green_report(self):
        with self.assertRaises(ValueError):
            validator['select']([], [])

    def test_filter(self):
        with tempfile.TemporaryDirectory() as tmp:
            fixture = Path(tmp)/'unit.json'
            fixture.write_text(json.dumps(dict(vs=['a_vs30'], ps=['b_ps30'])))
            self.assertEqual(validator['select']([fixture], ['b_']), [fixture])
            with self.assertRaises(ValueError):
                validator['select']([fixture], ['unrelated'])

    def test_one_pixel_regression_and_reused_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            a, b = root/'reference.png', root/'candidate.png'
            pixels = Image.new('RGB', (8, 8))
            pixels.save(a)
            pixels.putpixel((5, 3), (0, 1, 0))
            pixels.save(b)
            args = argparse.Namespace(out=root/'diff', traces=None, color=[(a, b)], depth=None,
                                      replay=None, program=[])
            self.assertEqual(validator['validate'](args), 2)
            result = json.loads((args.out/'summary.json').read_text())
            self.assertFalse(result['ok'])
            self.assertEqual(result['color']['frames'][0]['spatial']['peakXY'], [5, 3])
            with self.assertRaises(FileExistsError):
                validator['validate'](args)
            args.out = root/'match'
            args.color = [(a, a)]
            self.assertEqual(validator['validate'](args), 0)
