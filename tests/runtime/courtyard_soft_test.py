"""Offline courtyard filtering and capture-control regressions."""
from pathlib import Path
import runpy
import unittest

import numpy as np

scripts = Path(__file__).resolve().parents[2]/'scripts'
soft = runpy.run_path(str(scripts/'courtyard-soft.py'))
turn = runpy.run_path(str(scripts/'measure-courtyard-turn.py'))


class FilterTests(unittest.TestCase):
    def test_wrap_and_texel_centres(self):
        low = np.asarray([[0., 1., 0., 0.], [0., 1., 0., 0.]])
        high = soft['upsample'](low)
        np.testing.assert_allclose(high[0], [0, .25, .75, .75, .25, 0, 0, 0])
        for axis in (0, 1):
            np.testing.assert_allclose(soft['upsample'](np.roll(low, -1, axis)), np.roll(high, -2, axis))

    def test_filter_in_linear_space(self):
        top = np.full((4, 4, 3), 255, np.uint8)
        low = np.zeros((2, 2, 3), np.uint8)
        np.testing.assert_array_equal(soft['soften'](top, low, .5), 188)
        np.testing.assert_array_equal(soft['soften'](top, low, 1), top)
        np.testing.assert_array_equal(soft['soften'](top, low, 0), 0)
        self.assertRaises(ValueError, soft['soften'], top, low, 1.1)
        self.assertRaises(ValueError, soft['soften'], top, top)
        self.assertRaises(ValueError, soft['soften'], top, low[:, :, 0])

    def test_constant_and_checkered_surfaces(self):
        low = np.full((8, 8, 3), 128, np.uint8)
        top = np.full((16, 16, 3), 128, np.uint8)
        np.testing.assert_array_equal(soft['soften'](top, low), top)
        top[::2] = 152
        top[1::2] = 104
        result = soft['soften'](top, low)
        self.assertGreater(soft['stats'](result)['delta1'], 0)
        self.assertLess(soft['stats'](result)['delta1'], soft['stats'](top)['delta1'])

    def test_control_asset_mixup_rejected(self):
        metrics = {'ordinary': np.ones(4), 'close': np.ones(4)}
        samples = {k: (metrics, set(v)) for k, v in
                   dict(full='andr', plain='anr', flat='adr', tail='tnr', soft='sndr').items()}
        self.assertEqual(len(turn['check_bands'](samples)), 8)
        for key, bad in [('plain', 'adr'), ('flat', 'anr'), ('tail', 'anr'), ('soft', 'tndr'), ('soft', 'snxr')]:
            with self.subTest(key=key, bad=bad):
                self.assertRaises(ValueError, turn['check_bands'], {**samples, key: (metrics, set(bad))})


if __name__ == '__main__':
    unittest.main()
