from pathlib import Path
import sys
import unittest
from unittest.mock import patch

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'scripts'))
import replay_material as replay


class ReplayMaterial(unittest.TestCase):
    def test_explicit_window_still_requires_every_pass(self):
        frames = [dict(frame=i) for i in range(4)]
        rows = [dict(api='dx11', version=1, frame=i, material='fx', ps=['ps']) for i in range(4)]
        part = replay.window(frames, (1, 2))
        self.assertEqual(list(replay.select(rows, part, 'fx', 'ps', subset=True)), [1, 2])
        with self.assertRaises(ValueError):
            replay.select(rows[:2], part, 'fx', 'ps', subset=True)
        with self.assertRaises(ValueError):
            replay.select(rows, part, 'fx', 'ps')
        for bounds in [(2, 2), (1, 4), (2, 0)]:
            with self.assertRaises(ValueError):
                replay.window(frames, bounds)

    def diagnose(self, z, rasterized=0, passed=0, x=0, w=1, count=3):
        data = (f'event\t40\nviewport\t0\t0\t4\t4\ndepthTest\t1\ndepthClip\t1\n'
                f'rasterized\t{rasterized}\nps\t0\npassed\t{passed}\n'
                f'clip\t0\t{x}\t0\t{z}\t{w}\nclip\t1\t{x+.5}\t0\t{z}\t{w}\n'
                f'clip\t2\t{x}\t.5\t{z}\t{w}\n')
        with patch.object(Path, 'read_text', return_value=data):
            return replay.coverage(Path('.'), 40, count)

    def test_coverage_clipping(self):
        self.assertEqual(self.diagnose(.5, x=-3)['result'], 'outside_xy')
        self.assertEqual(self.diagnose(1.1)['result'], 'outside_depth')
        self.assertEqual(self.diagnose(.5, x=-1.2)['result'], 'unresolved')
        self.assertEqual(self.diagnose(.5, w=-1)['result'], 'unresolved')

    def test_prior_depth_must_occlude_entire_box(self):
        depth = np.zeros((4, 4, 2), dtype=np.uint32)
        with patch.object(replay, 'read', return_value=('D24S8', depth)):
            result = self.diagnose(.5, 1)
            self.assertEqual(result['screenBounds'], [2, 1, 3, 2])
            self.assertEqual(result['result'], 'behind_depth')
            depth[1, 2, 0] = 0xffffff
            self.assertEqual(self.diagnose(.5, 1)['result'], 'unresolved')
            self.assertEqual(self.diagnose(.5, 1, 1)['result'], 'samples_passed')

    def test_reject_invalid_coverage(self):
        for args in (dict(z=float('nan')), dict(z=.5, count=4), dict(z=.5, passed=2**64-1)):
            with self.assertRaises(ValueError):
                self.diagnose(**args)

    def test_keep_multiple_draws_per_frame(self):
        rows = [dict(api='dx11', version=1, frame=f, material='water', ps=['water_ps20b', 0, 1])
                for f in (18, 18, 19)]
        frames = [{'frame': 18}, {'frame': 19}]
        self.assertEqual(replay.select(rows, frames, 'water', 'water_ps20b')[18], rows[:2])
        for sample, sequence in [(rows[:2], frames), (rows, frames[:1]), (rows, [frames[0], {'frame': 20}])]:
            with self.assertRaises(ValueError):
                replay.select(sample, sequence, 'water', 'water_ps20b')

    def test_distinguish_alpha_and_stencil(self):
        before = np.zeros((1, 2, 4), dtype=np.uint8)
        after = before.copy()
        after[0, 0, 3] = 255
        after[0, 1, 1] = 1
        with patch.object(replay, 'read', side_effect=[
                ('DXGI-87', before), ('DXGI-87', after),
                ('D24S8', before[:,:,:2]), ('D24S8', after[:,:,:2])]):
            self.assertEqual(replay.measure(Path('.'), {}, [])['changed'], dict(rgb=1, depth=0, stencil=1))
