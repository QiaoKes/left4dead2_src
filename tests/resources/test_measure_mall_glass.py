"""Synthetic evidence gates for the mall transparency triplets."""
import runpy
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import numpy as np
from PIL import Image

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

    def test_capture_rejects_single_blank_frame_missing_change_and_excess_drift(self):
        with tempfile.TemporaryDirectory() as tmp, patch.dict(M['measure'].__globals__, ROOT=Path(tmp)):
            root = Path(tmp)
            folder = root / 'build/perf' / ('mall_glass-vis_' + RUN)
            folder.mkdir(parents=True)
            scenario = root / 'tests/runtime/mall_glass.txt'
            scenario.parent.mkdir(parents=True)
            scenario.write_text('jpeg front_on 100')
            (folder/'scenario.txt').write_text(f'jpeg vis_{RUN}_front_on 100')
            (folder/'exit.txt').write_text('0')
            (folder/'console.log').write_text(log())
            (folder/'game.log').write_text('ShaderAPI: connected shaderapidx11.dll\n'
                                           'DX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1')
            def frame(name, value, door=30):
                image = Image.new('L', (1280, 720), 30)
                image.paste(value, (592, 312, 688, 408))
                image.paste(door, (952, 312, 1048, 408))
                image.save(folder/(name+'.jpg'), quality=100)
            for view in M['VIEWS']:
                for state, enabled in M['STATES'].items():
                    frame(view+'_'+state, 60 if enabled else 48)
            self.assertEqual(len(M['measure'](RUN)['views']), 3)
            for name, value, door in [('front_off', 30, 30), ('front_off', 60, 30),
                                      ('front_return', 65, 30), ('front_off', 48, 38)]:
                frame(name, value, door)
                with self.subTest(name=name, value=value, door=door), self.assertRaises(ValueError):
                    M['measure'](RUN)
                frame(name, 48 if name == 'front_off' else 60)


if __name__ == '__main__':
    unittest.main()
