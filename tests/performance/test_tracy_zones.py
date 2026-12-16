from pathlib import Path
import runpy
import tempfile
import unittest

summarize = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/tracy-zones.py'))['summarize']


class TracyZones(unittest.TestCase):
    def test_simulation_groups_complete_ticks_on_same_thread(self):
        zones = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/tracy-zones.py'))
        result = zones['simulation']({
            'main': [(0, 10_000_000, 'Sim.Tick'), (1, 3_000_001, 'Sim.Move'),
                     (9_000_000, 11_000_000, 'Sim.Send'), (11_000_000, 13_000_000, 'Sim.Tick')],
            'worker': [(1, 9_000_000, 'Sim.Move')]})
        self.assertEqual(result['ticks'], 2)
        self.assertEqual(result['calls'], {'Sim.Tick': 2, 'Sim.Move': 1})
        self.assertEqual(result['inclusiveNsPerCall'], {'Sim.Tick': 6000000, 'Sim.Move': 3000000})
        self.assertEqual(result['inclusiveMsPerTick'], {'Sim.Tick': 6, 'Sim.Move': 1.5})
        self.assertEqual(result['slowTickInclusiveMs']['Sim.Move'], 3)

    def test_complete_zones_and_markers(self):
        with tempfile.TemporaryDirectory() as root:
            p = Path(root)
            markers = p / 'markers.csv'
            markers.write_text('MessageName,total_ns\nProbe.Before,0\nProbe.Horde,10000000\n')
            with self.assertRaises(ValueError):
                summarize(p)
            markers.write_text(markers.read_text() + 'Probe.End,6000000000\n')
            (p / 'zones.csv').write_text(
                'name,ns_since_start,exec_time_ns\nHost.Frame,1,1000000\n'
                'Host.Frame,10000000,2000000\nHost.Frame,5000000000,4000000\n'
                'Mat.Wait,9000000,2000000\nMat.Wait,4009000000,2000000\n')
            result = summarize(p)
            self.assertEqual(result['horde']['inclusiveMsPerFrame']['Host.Frame'], 3)
            self.assertEqual(result['horde']['inclusiveMsPerFrame']['Mat.Wait'], 1)
            self.assertNotIn('Mat.Wait', result['first4s']['inclusiveMsPerFrame'])
