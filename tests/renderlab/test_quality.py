import importlib.util
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

import numpy as np

from scripts.lab_quality import compare, temporal


class QualityTests(unittest.TestCase):
    def test_signed_hdr_and_one_pixel_region(self):
        ref = np.array([[[4., -1., .5]]])
        result = compare(ref, ref + np.array([[[3., 0., -4.]]]))
        self.assertAlmostEqual(result['mae'], 7/3)
        self.assertAlmostEqual(result['rmse'], np.sqrt(25/3))
        self.assertEqual(result['max_error'], 4)
        self.assertEqual(result['p95_error'], 4)
        json.dumps(result, allow_nan=False)

    def test_ssim_constant_luminance_and_spatial_structure(self):
        white = np.ones((32, 32, 3))
        result = compare(white, 0*white)
        self.assertAlmostEqual(result['ssim'], .0001 / (.5**2 + .0001))
        white[::2] = 0
        self.assertAlmostEqual(compare(white, white)['ssim'], 1)
        self.assertLess(compare(white, 1-white)['ssim'], 0)

    def test_gains_do_not_hide_regression_or_perfect_baseline(self):
        ref = np.ones((16, 16, 3))
        result = compare(ref, ref*.75, ref*.5)
        self.assertAlmostEqual(result['mae_gain_pct'], 50)
        self.assertGreater(result['ssim_gain'], 0)
        worse = compare(ref, ref*.75, ref)
        self.assertLess(worse['mae_gain'], 0)
        self.assertLess(worse['ssim_gain'], 0)
        self.assertNotIn('mae_gain_pct', worse)

    @unittest.skipUnless(importlib.util.find_spec('flip_evaluator'), 'optional HDR-FLIP wheel')
    def test_flip_black_oracle_and_local_highlight(self):
        ref = np.zeros((64, 64, 3), dtype=np.float32)
        bright = ref.copy()
        bright[20:30, 20:30] = 4
        result = compare(ref, ref, bright, flip=True)
        self.assertAlmostEqual(result['flip_mean'], 0)
        self.assertGreater(result['baseline_flip_max'], result['baseline_flip_mean'])
        self.assertGreater(result['flip_gain'], 0)

    def test_missing_flip_cannot_silently_pass(self):
        image = np.zeros((8, 8, 3))
        with patch.dict(sys.modules, flip_evaluator=None):
            with self.assertRaisesRegex(RuntimeError, 'flip-evaluator'):
                compare(image, image, flip=True)

    def test_motion_and_true_lighting_change_are_not_flicker(self):
        ref = np.zeros((3, 8, 9, 3))
        ref[1] = 4
        actual = ref.copy()
        actual[0, 2, 4] += 1
        actual[1, 3, 2] += 1
        actual[2, 2, 4] += 1
        shifts = [(-2, 1), (2, -1)]
        result = temporal(ref, actual, shifts)
        self.assertEqual(result['valid_pairs'], 98)
        self.assertEqual(result['residual_max'], 1)
        self.assertEqual(result['flicker_max'], 0)
        self.assertGreater(temporal(ref, actual)['flicker_mae'], 0)
        actual[2, 2, 4] -= 2
        self.assertEqual(temporal(ref, actual, shifts)['flicker_max'], 2)

    def test_occlusion_and_uncovered_border(self):
        ref = np.zeros((2, 8, 8, 3))
        actual = ref.copy()
        actual[1, :, 0] = 9
        actual[1, 4, 4] = 3
        visible = np.ones((2, 8, 8), bool)
        visible[1, 4, 4] = False
        result = temporal(ref, actual, [(1, 0)], visible)
        self.assertEqual(result['valid_pairs'], 55)
        self.assertEqual(result['flicker_max'], 0)
        self.assertEqual(result['residual_max'], 9)

    def test_rejects_invalid_evidence(self):
        frame = np.ones((8, 8, 3))
        for bad in (frame[:1], frame*float('nan'), frame.astype(np.uint8), frame[..., 0]):
            with self.assertRaises(ValueError):
                compare(frame, bad)
        clip = np.stack([frame, frame])
        for shift in ([(.5, 0)], [(0, 9)], []):
            with self.assertRaises(ValueError):
                temporal(clip, clip, shift)
        with self.assertRaises(ValueError):
            temporal(clip, clip, valid=np.zeros(clip.shape[:3], bool))
