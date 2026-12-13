"""Reject silent or mismatched clothing frames even when the server logged a pose."""
from pathlib import Path
import runpy
import unittest
from unittest.mock import patch

try:
    suite = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/measure-survivor-motion.py'))
except ModuleNotFoundError as error:
    if error.name not in ('PIL', 'numpy'):
        raise
    raise unittest.SkipTest('Install NumPy and Pillow') from error

np = suite['np']
compare = suite['compare']


class ClothingMotion(unittest.TestCase):
    def setUp(self):
        self.control = np.zeros((3, 8, 4, 2, 2), np.float32)
        self.control += np.arange(8)[None, :, None, None, None] * 3
        self.control[1] += 6
        self.normal = self.control.copy()
        self.normal[1] += 1

    def test_both_directions_must_move_and_match(self):
        arc = np.zeros((33, 4, 5, 5), np.float32)
        arc[:] = np.abs(np.arange(33) - 16)[:, None, None, None] * 3
        check = suite['arc_metrics']
        self.assertEqual(check(arc)['maxReturn'].max(), 0)
        with self.assertRaisesRegex(ValueError, 'Incomplete'):
            check(arc[:-1])
        arc[25, 1] += 9
        with self.assertRaisesRegex(ValueError, 'reverse'):
            check(arc)
        arc[25, 1] = arc[24, 1]
        with self.assertRaisesRegex(ValueError, 'Frozen'):
            check(arc)

    def test_aa_needs_three_distinct_captures(self):
        with self.assertRaisesRegex(ValueError, 'distinct'):
            suite['compare_smaa'](['a', 'b', 'a'])

    def test_aa_rejects_unmatched_settings_and_exposure(self):
        compare_modes = suite['compare_smaa']
        arc = np.broadcast_to(np.abs(np.arange(33) - 16)[:, None, None, None] * 3., (33, 4, 5, 5))
        base = self.normal, {'scenario': 'fixed'}, arc
        for reason, mismatch in [
                ('settings', (self.normal, {'scenario': 'changed'}, arc)),
                ('illumination', (self.normal, base[1], arc + 2))]:
            with self.subTest(reason=reason), patch.dict(compare_modes.__globals__,
                    read_capture=lambda run, bc5, mode: mismatch if mode == 2 else base):
                with self.assertRaisesRegex(ValueError, reason):
                    compare_modes(['a', 'b', 'c'])

    def test_reversible_light(self):
        self.assertEqual(compare(self.normal, self.control)['litDifference'], [1] * 4)

    def test_frozen_model(self):
        self.normal[:, 4, 2] = self.normal[:, 3, 2]
        with self.assertRaisesRegex(ValueError, 'frozen pose: mechanic'):
            compare(self.normal, self.control)

    def test_light_missing_on_one_model(self):
        self.control[1, 3, 0] = self.control[0, 3, 0]
        with self.assertRaisesRegex(ValueError, 'missing light: coach'):
            compare(self.normal, self.control)

    def test_wrong_pose_after_light(self):
        self.normal[2, 0, 1] = self.normal[0, 7, 1]
        with self.assertRaisesRegex(ValueError, 'light-off mismatch: gambler'):
            compare(self.normal, self.control)

    def test_duplicate_capture(self):
        with self.assertRaisesRegex(ValueError, 'Identical'):
            compare(self.normal, self.normal)


if __name__ == '__main__':
    unittest.main()
