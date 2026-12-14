"""Exercise the StudioRender evidence checks without a game client."""
from pathlib import Path
import runpy
import unittest

import numpy as np

suite = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/measure-studio-decal.py'))
RUN = '0123456789'


def trace():
    lines = ['Map: c1m2_streets', 'DX11_SMAA mode=2 size=1280x720 passes=3',
             'PANEL models/survivors/survivor_gambler.mdl (vector : (2300, 4770, 448))']
    for phase in suite['PHASES']:
        lines.extend([f'PANEL_{phase} ', f'"r_modelwireframedecal" = "{int(phase == "wire")}"',
                      '0 decals: 0 permanent, 0 dynamic', 'setpos 2300 4890 506;setang 6 -90 0',
                      f"Wrote 'screenshots/vis_{RUN}_panel_{phase}.jpg'"])
    return '\n'.join(lines + ['STUDIO_DECAL_END '])


class StudioDecalTests(unittest.TestCase):
    def test_moving_decal_needs_clean_controls_on_both_sides(self):
        clean = np.zeros((9, 40, 60, 3), dtype=np.uint8)
        marked = clean.copy()
        for i in range(9):
            x = abs(i-4)*6
            clean[i, :, x:x+16] = 80
            marked[i] = clean[i]
            marked[i, 5:20, x:x+12] = 120
        frames = np.stack([clean, marked, clean])
        check = suite['motion_metrics']
        self.assertEqual(check(frames)['recoveredByPose'], [180]*9)
        for dst, src in [((1, 4), (0, 4)), ((2, 2), (1, 2)),
                         ((1, 8), (1, 7)), ((0, 2), (0, 1))]:
            bad = frames.copy()
            bad[dst] = frames[src]
            with self.assertRaises(ValueError):
                check(bad)

    def test_projected_door_retains_both_marks(self):
        model = 'props_doors/checkpoint_door_02.mdl'
        build = f'STUDIO_DECAL_BUILD model={model} bones=3 meshes=1 vertices=2346 scratch=28176'
        add = f'STUDIO_DECAL_ADD model={model} lod=1 vertices=462 indices=1011 total_indices='
        log = '\n'.join(['PANEL_before', build, add+'1011', 'PANEL_single', build, add+'2022',
                         'PANEL_double', 'PANEL_wire', 'PANEL_restored', 'PANEL_clear'])
        check = suite['projection']
        self.assertEqual(check(log, 'models/'+model)['scratchBytes'], 28176)
        for broken in [log.replace('2022', '1011'), log.replace('28176', '0'),
                       log.replace('lod=1', 'lod=0'), log.replace(build, '', 1),
                       log + '\nUnable to append decal geometry']:
            with self.assertRaises(ValueError):
                check(broken, 'models/'+model)

    def test_capture(self):
        self.assertEqual(suite['inspect'](trace(), RUN), 'models/survivors/survivor_gambler.mdl')

    def test_trace_failures(self):
        for old, new in [('0 decals: 0 permanent, 0 dynamic', '1 decals: 0 permanent, 1 dynamic'),
                         ('= "1"', '= "0"'), ('506;setang', '505;setang'), ('-90 0', 'nan 0'),
                         ('PANEL_wire', 'PANEL_restored'), ('panel_single.jpg', 'panel_before.jpg'),
                         ('4770, 448', '4770, 446'), ('STUDIO_DECAL_END', ''),
                         ('PANEL_before', 'Unknown command: r_drawmodeldecals\nPANEL_before')]:
            with self.subTest(old=old), self.assertRaises(ValueError):
                suite['inspect'](trace().replace(old, new, 1), RUN)

    def test_reversible_and_replaced(self):
        clean = np.full((40, 40, 3), 200, np.uint8)
        decal = clean.copy()
        decal[:20, :20] = 80
        frames = [clean, decal, decal, clean, decal, clean]
        result = suite['metrics'](frames)
        self.assertEqual(result['recovered'], 400)
        self.assertEqual(result['singleToDouble'], 0)
        for index in range(6):
            broken = frames.copy()
            broken[index] = decal if frames[index] is clean else clean
            with self.subTest(index=index), self.assertRaises(ValueError):
                suite['metrics'](broken)

    def test_unrelated_change_elsewhere_is_not_recovery(self):
        clean = np.zeros((50, 50, 3), np.uint8)
        mark = clean.copy()
        mark[:20, :20] = 60
        other = np.roll(mark, 25, axis=1)
        with self.assertRaises(ValueError):
            suite['metrics']([clean, other, mark, clean, mark, clean])


if __name__ == '__main__':
    unittest.main()
