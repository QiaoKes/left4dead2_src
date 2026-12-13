"""Reject silent or mismatched clothing frames even when the server logged a pose."""
from pathlib import Path
import runpy
import unittest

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
