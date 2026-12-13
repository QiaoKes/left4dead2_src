"""Synthetic evidence gates for the mall transparency triplets."""
import runpy
import unittest
from pathlib import Path

import numpy as np

M = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/measure-mall-glass.py'))
RUN = '0123456789'


def log():
    lines = ['Map: c1m3_mall', 'DX11_SMAA mode=2 size=1280x720 passes=3',
             'VPK_SOURCE file=materials/glass/hotel_glass001.vmt winner="game/left4dead2/pak01_dir.vpk"',
             'DX11_TEXTURE name=glass/hotel_glass001 size=256x256 levels=4 format=15']
    lines += [f'DX11_ORDER frame=10 seq={i} mainRT=1 view=main stage={s}' for i, s in enumerate(M['ORDER'], 1)]
    for view, (pose, probe, _) in M['VIEWS'].items():
        for state, enabled in M['STATES'].items():
            name = view+'_'+state
            lines.extend([f'GLASS_{name} ', f'"r_drawtranslucentworld" = "{enabled}"',
                          f'hit material "maps/c1m3_mall/glass/hotel_glass001_{probe}"',
                          'setpos %s %s %s;setang %s %s %s' % pose,
                          f"Wrote 'screenshots/vis_{RUN}_{name}.jpg'"])
    return '\n'.join(lines + ['GLASS_END '])


class GlassTests(unittest.TestCase):
    def test_complete_camera_and_order(self):
        result = M['inspect'](log(), RUN)
        self.assertEqual(result['orderedFrames'], 1)
        self.assertEqual(len(result['crosshair']), 9)

    def test_wrong_layer_pose_source_order_and_image_are_rejected(self):
        for old, new in [('= "0"', '= "1"'), ('541 -4683', '543 -4683'),
                         ('left4dead2/pak01', 'addons/pak01'), ('stage=translucent_end', 'stage=other'),
                         ('front_on.jpg', 'front_off.jpg'), ('GLASS_angle_return', 'GLASS_angle_off'),
                         ('mode=2', 'mode=1'), ('mainRT=1', 'mainRT=0'),
                         ('size=256x256 levels=4 format=15', 'size=128x128 levels=3 format=15'),
                         ('hotel_glass001_855_-5088_580', 'hotel_glass001_bad')]:
            with self.subTest(old=old), self.assertRaises(ValueError):
                M['inspect'](log().replace(old, new), RUN)

    def test_rgb_differences_and_return_drift(self):
        frames = [np.zeros((720, 1280, 3), dtype=np.float32) for _ in range(3)]
        frames[1][312:408, 592:688, 0] = 90
        frames[2][312:408, 592:688, 0] = 3
        row = M['region'](frames, 640)
        self.assertEqual((row['onOffMAE'], row['offReturnMAE'], row['returnDriftMAE']), (30, 29, 1))
        self.assertEqual(M['region'](frames, 1000)['onOffMAE'], 0)


if __name__ == '__main__':
    unittest.main()
