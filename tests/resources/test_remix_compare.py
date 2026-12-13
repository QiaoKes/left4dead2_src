"""Check pose association and grayscale measurements without a game install."""
import runpy
import unittest
from pathlib import Path

from PIL import Image

MOD = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/remix-compare.py'))


class CompareTests(unittest.TestCase):
    def test_metrics(self):
        image = Image.new('L', (1280, 720), 0)
        image.putpixel((1, 0), 255)
        self.assertEqual(MOD['metrics'](image, (0, 0, 3, 1)), dict(mean=85., horizontalDelta=255.))
        with self.assertRaises(ValueError):
            MOD['metrics'](Image.new('L', (12, 12)), (0, 0, 3, 1))

    def test_unsettled_or_unpaired_poses_are_rejected(self):
        log = ''
        for name, (view, _) in MOD['VIEWS'].items():
            fields = [str(n) for n in view]
            log += 'setpos '+' '.join(fields[:3])+';setang '+' '.join(fields[3:])+'\n'
            log += f"Wrote 'screenshots/vis_0123456789_{name}.jpg'\n"
        poses = MOD['poses']
        self.assertEqual(len(poses(log, '0123456789')), 3)
        for altered in [log+log, log.replace('1870', '1870.1'), log.replace('hotel_props', 'hotel_other'),
                        log.replace('setpos ', 'missing '), log.replace('1870', 'nan')]:
            with self.assertRaises(ValueError):
                poses(altered, '0123456789')


if __name__ == '__main__':
    unittest.main()
