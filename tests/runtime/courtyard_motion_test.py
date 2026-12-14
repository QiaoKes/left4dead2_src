"""Offline controls for automatic-exposure courtyard sampling."""
from pathlib import Path
import runpy
import unittest
from unittest.mock import patch

import numpy as np

motion = runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/measure-courtyard-motion.py'))
scenario = Path(__file__).with_name('courtyard_motion.txt').read_text()+'-moveright\n'
log = ('COURTYARD_MOTION_AUTO\nDX11: post histogram=1 clientScale=1.0010 appliedScale=1.0010 LUT=0.000\n'
       'SWEEP_START\nCOURTYARD_MOTION_END\n')


class MotionTests(unittest.TestCase):
    def test_ground_walk_requires_observed_speed_and_collision(self):
        script = 'noclip\nnoclip\n+speed\n+moveright\n-speed\n-moveright\n'
        velocity = 'WALK_VEL (vector : (77.04, 35.92, 0.0))\n'
        trace = 'noclip ON\nnoclip OFF\nSWEEP_START\n' + velocity * 48
        check = motion['walk_speed']
        self.assertEqual(check(trace, script)['atSpeed'], 48)
        for bad in [trace.replace('OFF', 'ON'), trace.replace('77.04', '30'),
                    trace.replace('77.04', '200'), trace + velocity]:
            with self.assertRaises(ValueError):
                check(bad, script)

    def setUp(self):
        self.poses = np.array([[2260+i, 4760+i*np.tan(np.radians(25)), 500., 19., 115., 0.]
                               for i in range(0, 65, 2)])
        self.stats = np.array([[80+i, 8, 4, 2] for i in range(33)], dtype=float)

    def test_strip_alignment_removes_motion_and_uniform_gain(self):
        base = np.random.default_rng(2).uniform(30, 170, (16, 160)).astype(np.float32)
        changed = np.roll(base, -7, axis=1) + 20
        changed[8:] = np.roll(base[8:], -12, axis=1) - 4
        errors, shifts = motion['track_floor'](base, changed)
        np.testing.assert_array_equal(shifts, [-7, -12])
        self.assertLess(errors.max(), .001)
        changed[:, 60:90:2] += 35
        errors, _ = motion['track_floor'](base, changed)
        self.assertGreater(errors.min(), 2)

    def test_untrackable_floor_is_rejected(self):
        blank = np.zeros((8, 120))
        self.assertRaisesRegex(ValueError, 'shift', motion['track_floor'], blank, blank)

    def test_eye_height_projection_preserves_static_rows_and_tracks_bob(self):
        project = motion['compensate_eye_height']
        rows = np.broadcast_to(np.arange(168, dtype=np.float32)[:, None], (168, 416))
        still, dy = project(rows, 510., 510.)
        np.testing.assert_array_equal(still, rows[4:-4])
        self.assertEqual(dy, 0)
        above, peak = project(rows, 510., 510.125)
        below, _ = project(rows, 510., 509.875)
        self.assertTrue(np.all(above > still))
        self.assertTrue(np.all(below < still))
        self.assertGreater(above[-1, 0]-still[-1, 0], above[0, 0]-still[0, 0])
        self.assertAlmostEqual(peak, .60, places=2)
        for height in (np.nan, 511., 509.):
            self.assertRaises(ValueError, project, rows, 510., height)

    def test_duplicate_positions_and_interpolation(self):
        self.poses[1] = self.poses[0]
        result = motion['trajectory'](self.poses, self.stats)
        self.assertEqual(result['distinctX'], 32)
        self.assertEqual(result['mean'][:3], [80.5, 82., 84.])
        self.assertEqual(result['sampleX'][-1], 2308)
        self.assertEqual(result['maxStepMean'], 2.)

    def test_rejects_camera_drift_missing_samples_and_blank_floor(self):
        for index, value in [(0, 2261.), (1, 4760.), (2, np.nan), (3, 19.02), (4, 0.)]:
            poses = self.poses.copy()
            poses[5, index] = value
            self.assertRaises(ValueError, motion['trajectory'], poses, self.stats)
        for end in [10, 22]:
            poses = self.poses.copy()
            poses[end:] = poses[end]
            self.assertRaises(ValueError, motion['trajectory'], poses, self.stats)
        poses = self.poses.copy()
        poses[2:12] = poses[1]
        self.assertRaisesRegex(ValueError, 'Sparse', motion['trajectory'], poses, self.stats)
        self.stats[3] = 0
        self.assertRaises(ValueError, motion['trajectory'], self.poses, self.stats)

    def test_requires_active_histogram_and_continuous_input(self):
        self.assertEqual(motion['exposure'](log, scenario), [1.001])
        for bad in [log.replace('histogram=1', 'histogram=0'), log.replace('SWEEP_START', ''),
                    log.replace('appliedScale=1.0010', 'appliedScale=0.0000')]:
            self.assertRaises(ValueError, motion['exposure'], bad, scenario)
        for bad in [scenario.replace('scale 0', 'scale 1'), scenario+'mat_picmip -1\n',
                    scenario.replace('-moveright', ''), scenario+'+moveright\n']:
            self.assertRaises(ValueError, motion['exposure'], log, bad)

    def test_rejects_mixed_captures(self):
        compare = motion['compare']
        with patch.dict(compare.__globals__, inspect=lambda run, variant: ({}, (run, 'same'))):
            self.assertRaisesRegex(ValueError, 'Different runtime', compare, 'one', 'two')


if __name__ == '__main__':
    unittest.main()
