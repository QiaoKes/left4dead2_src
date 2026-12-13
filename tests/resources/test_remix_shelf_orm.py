"""Small BC7 fixtures and the shelf channel comparison reference convention."""
import runpy
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parents[2] / 'scripts'
MEASURE = runpy.run_path(str(HERE / 'measure-shelf-orm.py'))


class ShelfChannelTests(unittest.TestCase):
    def test_channel_changes_are_relative_to_recode(self):
        modes = MEASURE['MODES']
        samples = {name: (np.full((20, 6), i), np.full((20, 6), 30)) for i, name in enumerate(modes)}
        results = MEASURE['paired']([{} for _ in modes], samples)
        self.assertEqual([row['strips']['gapChange'] for row in results], [0, -1, -1, -2, -3])
        with self.assertRaises(ValueError):
            MEASURE['compare'](['0'*10] * len(modes))


class ShelfCodecTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            cls.mod = runpy.run_path(str(HERE / 'remix-shelf-orm.py'))
        except ModuleNotFoundError as error:
            if error.name != 'ispc_texcomp':
                raise
            raise unittest.SkipTest('Install ispc_texcomp to exercise the BC7 codec') from error

    def test_full_block_and_independent_tail_levels(self):
        for size in (8, 4, 2, 1):
            pixels = Image.new('RGBA', (size, size), (102, 46, 222, 255))
            block = self.mod['CODEC']['encode'](pixels, 'orm')
            source = self.mod['decode'](block, size)
            outputs, stats = self.mod['encode_level'](block, size)
            for mode, change in {'recode': None, 'ao': (0, 255), 'roughness': (1, 128), 'metallic': (2, 0)}.items():
                target = source.copy()
                if change:
                    target[..., change[0]] = change[1]
                result = self.mod['decode'](outputs[mode], size)
                np.testing.assert_allclose(result[..., :3], target[..., :3], atol=2, rtol=0)
                self.assertEqual(stats[mode]['rms8'], self.mod['rms'](result, target))
                self.assertEqual(len(outputs[mode]), max(4, size)**2)
            self.assertEqual(stats['recode']['versusRecodeRms8'], [0, 0, 0])

    def test_reject_foreign_or_partial_input(self):
        for data in (b'', bytes(148), bytes(1398276)):
            with self.assertRaises(ValueError):
                self.mod['convert'](data)
        for length in (15, 17):
            with self.assertRaises(ValueError):
                self.mod['decode'](bytes(length), 2)


if __name__ == '__main__':
    unittest.main()
