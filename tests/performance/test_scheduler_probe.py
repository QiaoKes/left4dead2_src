"""Offline checks for wake-up clustering."""
from pathlib import Path
import runpy
import unittest

cadence = runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/scheduler-probe.py'))['cadence']


def readings(peaks):
    return [(0, t, 1000, 2, 4 if t in peaks else 1)
            for t in sorted(set(range(0, 20000, 100)) | set(peaks))]


class SchedulerProbeTests(unittest.TestCase):
    def test_cluster_and_skip_one_missing_peak(self):
        result = cadence(readings([1000, 1008, 4040, 7090, 10130, 16210]))
        self.assertEqual(result, (3.04, 3, 4))

    def test_irregular_or_too_short(self):
        for peaks in ([], [500, 1500, 2500], [500, 1500, 3000, 6500, 13100]):
            self.assertIsNone(cadence(readings(peaks)))
