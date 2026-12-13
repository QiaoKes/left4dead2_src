"""Replay malformed animation traces without a client."""
from pathlib import Path
import runpy
import unittest

samples = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/measure-infected.py'))['samples']


class InfectedTests(unittest.TestCase):
    def setUp(self):
        self.log = '\n'.join(f'ANIMATION_SAMPLE frame={i} time={i} entity=55 sequence=93 cycle=0.{i:02d} '
                             f'origin={i},2,3 wound=0 burning={int(i >= 8)}' for i in range(17))

    def test_valid_capture(self):
        self.assertEqual(len(samples(self.log)), 17)

    def test_missing_replaced_or_wrong_state(self):
        for key, value in [('frame=5 ', 'frame=6 '), ('entity=55', 'entity=14'),
                           ('wound=0', 'wound=1'), ('burning=0', 'burning=1'), ('time=4 ', 'time=8 ')]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                samples(self.log.replace(key, value, 1))

    def test_repeated_cycle_or_origin(self):
        import re
        for key in ('cycle', 'origin'):
            with self.subTest(key=key), self.assertRaises(ValueError):
                samples(re.sub(key+r'=[^ ]+', key+'=0', self.log))


if __name__ == '__main__':
    unittest.main()
