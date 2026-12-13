"""Synthetic RGB samples exercise the acceptance thresholds without a client."""
import runpy
import unittest
from pathlib import Path

try:
    module = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/measure-smoke-occlusion.py'))
except ModuleNotFoundError as error:
    if error.name not in ('PIL', 'numpy'):
        raise
    raise unittest.SkipTest('Install NumPy and Pillow') from error

np = module['np']
metrics = module['metrics']


class SmokeOcclusionTests(unittest.TestCase):
    def setUp(self):
        self.frames = {name: [np.zeros((10, 10, 3), np.float32) for _ in range(3)] for name in module['NAMES']}
        for name in ('out_2', 'out_3', 'out_4', 'open', 'back_0', 'back_1', 'revealed', 'restored'):
            self.frames[name][0][:] = [210, 120, 50]
        for name in ('out_1', 'back_2'):
            self.frames[name][0][:, :4] = [210, 120, 50]
        self.frames['revealed'][1][:] = 12
        self.frames['restored'][2][3:, :, 0] = 20

    def test_sweep_and_ceiling_diagnostic(self):
        report = metrics(self.frames)
        self.assertEqual(report['warmFraction']['back_2'], .4)
        self.assertEqual(report['ceilingRowPixels'], {'clear': 0, 'restored': 10, 'cleared': 0})
        self.assertEqual(report['residual'], 0)

    def test_rejects_hidden_fire_missing_motion_or_residual(self):
        for key, replace in [('covered', 'open'), ('covered_return', 'open'), ('cleared', 'open'),
                             ('out_1', 'open'), ('back_2', 'clear'), ('restored', 'clear'), ('open', 'clear')]:
            with self.subTest(frame=key), self.assertRaises(ValueError):
                metrics({**self.frames, key: self.frames[replace]})

    def test_rejects_smoke_loss_and_non_fire_disagreement(self):
        self.frames['revealed'][1][:] = 0
        with self.assertRaisesRegex(ValueError, 'plume'):
            metrics(self.frames)
        self.frames['revealed'][1][:] = 12
        self.frames['back_4'][0][:] = 18
        with self.assertRaisesRegex(ValueError, 'Covered'):
            metrics(self.frames)


if __name__ == '__main__':
    unittest.main()
