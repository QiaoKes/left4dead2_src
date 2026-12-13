import runpy
import unittest
from pathlib import Path

suite = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/measure-shelf-reflections.py'))


class ShelfReflections(unittest.TestCase):
    def test_return_path_is_checked_against_the_capture(self):
        log = '\n'.join(
            f"setpos {2210+dx} 6280 2728;setang 17 90 0\nWrote 'screenshots/vis_test_shelf_{i}.jpg'"
            for i, dx in enumerate(suite['OFFSETS']))
        check = suite['validate_poses']
        check(log, 'test')
        for broken in [log.replace('2194', '2195'), log.replace('shelf_6', 'shelf_4'),
                       log.rsplit('\n', 1)[0], log.replace('setpos 2210', 'setpos nan')]:
            with self.assertRaises(ValueError):
                check(broken, 'test')

    def test_reused_mode(self):
        with self.assertRaisesRegex(ValueError, 'distinct'):
            suite['compare'](['a', 'a', 'b'])
