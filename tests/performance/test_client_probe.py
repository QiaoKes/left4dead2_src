"""Offline checks for the single-session DX11 client probe."""
import runpy
from pathlib import Path
import unittest

probe = runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/client-probe.py'))


class ClientProbeTests(unittest.TestCase):
    def test_cross_boundary_and_duplicate_slow_frames(self):
        text = '''PERF_DX11_DETAIL qpc=101 interval_ms=10 slow=0 samples=120 map_ms=6 map_n=30
PERF_DX11_DETAIL qpc=120 interval_ms=10 slow=1 samples=1 map_ms=5 map_n=6
PERF_DX11_DETAIL qpc=130 interval_ms=20 slow=0 samples=120 map_ms=12 map_n=240
PERF_DX11_DETAIL qpc=150 interval_ms=18 slow=0 samples=120 map_ms=24 map_n=720'''
        data = probe['records'](text, 'PERF_DX11_DETAIL')
        result = probe['aggregate_dx'](data, 100, 150, 1000)
        self.assertEqual(result['samples'], 120)
        self.assertEqual(result['perPresent']['map_n'], 2)
        self.assertAlmostEqual(result['perPresent']['map_ms'], .1)
        with self.assertRaises(ValueError):
            probe['aggregate_dx'](data, 100, 125, 1000)

    def test_unequal_wall_time_and_cycles(self):
        marks = {}
        for i, key in enumerate(('begin', 'setup', 'view', 'swap', 'finish', 'end')):
            marks[key+'_qpc'] = 1000+i*50
            marks[key+'_cycles'] = 1000+i*4
        spans = probe['stages'](marks, 10000)
        self.assertEqual(spans['finish_ms'], 5)
        self.assertEqual(spans['finish_cycles'], 4)
        marks['finish_qpc'] = 0
        self.assertEqual(probe['stages'](marks, 10000), {})

    def test_nearest_rank(self):
        result = probe['stats'](range(1, 101))
        self.assertEqual((result['p50'], result['p99'], result['peak']), (50, 99, 100))


if __name__ == '__main__':
    unittest.main()
