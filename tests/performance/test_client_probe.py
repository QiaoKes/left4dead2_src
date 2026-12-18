"""Offline checks for the single-session DX11 client probe."""
import runpy
import json
import tempfile
from pathlib import Path
import unittest

probe = runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/client-probe.py'))


class ClientProbeTests(unittest.TestCase):
    def test_overlap_resorts_tail_and_excludes_async_hosts(self):
        data = [dict(qpc=t,frame=i,server_ms=s,render_ms=r,join_ms=0)
                for i,(t,s,r) in enumerate([(0,0,0),(15,8,6),(27,1,10)])]
        out = probe['overlap_estimate'](data,1000)
        self.assertEqual(out['observed']['slow1Ms'],15)
        self.assertEqual(out['fullOverlap'],dict(meanMs=10,slow1Ms=11))
        data[1]['join_ms'] = 1
        self.assertIsNone(probe['overlap_estimate'](data,1000))

    def test_slow_host_skips_missing_frames_and_uses_ending_segments(self):
        rows = [dict(frame=i, qpc=i*10, server_ms=i) for i in range(102)]
        rows[-1]['qpc'] += 20
        rows[-2]['qpc'] += 5
        rows.append(dict(frame=105, qpc=3000, server_ms=999))
        self.assertEqual(probe['slow_host_segments'](rows, 1000),
                         dict(count=2, interval_ms=20, server_ms=100.5))
        self.assertIsNone(probe['slow_host_segments'](rows[-2:], 1000))

    def test_queue_includes_slow_and_excludes_boundary(self):
        logs = [dict(start_qpc=t, qpc=t+10, slow=1, waits=2, acquires=0,
                     wait_ms=3, handoff_ms=.1) for t in (99,110,130,140)]
        result = probe['aggregate_queue'](logs,100,150)
        self.assertEqual(result['samples'],2)
        self.assertEqual(result['wait_ms'],3)
        self.assertIsNone(probe['aggregate_queue'](logs,100,120))

    def test_rate_uses_both_endpoints_and_slowest_percent(self):
        frames = [dict(QPCTime=q, msBetweenPresents=ms) for q,ms in
                  [(99, 5), (100, 1), (102, 2), (110, 8), (120, 10)]]
        self.assertEqual(probe['rate'](frames, 100, 120), dict(presents=2, fps=200, low1=125))
        self.assertIsNone(probe['rate'](frames, 100, 101))

    def test_baseline_requires_camera_and_workload_match(self):
        with tempfile.TemporaryDirectory() as tmp:
            def capture(tag, pose='setpos 1 2 3', mode='mob', args='-w 2560'):
                path = Path(tmp)/tag
                path.mkdir(exist_ok=True)
                meta = dict(Map='c1m2', Scene='horde', Seconds=20, Warmup=8,
                            Command=f'{args} -testscript perf_{tag}.txt')
                (path/'run.json').write_text(json.dumps(meta))
                (path/'summary.json').write_text(json.dumps(dict(Poses=[pose])))
                (path/'perf.txt').write_text(f'echo {tag} PERF_BEGIN\nz_spawn {mode}\n')
                return path
            reference = capture('aa')
            self.assertEqual(probe['identity'](reference), probe['identity'](capture('bb')))
            for changed in [dict(pose='setpos 2 3 4'), dict(mode='single'), dict(args='-w 1280')]:
                with self.assertRaisesRegex(ValueError, 'baseline'):
                    probe['analyze'](capture('bb', **changed), reference)

    def test_cross_boundary_and_slow_frames(self):
        data = [dict(qpc=t, interval_ms=10, slow=1, map_n=3, map_ms=.2) for t in (101,120,130,150)]
        result = probe['aggregate_dx'](data,100,150,1000)
        self.assertEqual(result['samples'],2)
        self.assertAlmostEqual(result['perPresent']['map_ms'],.2)
        with self.assertRaises(ValueError):
            probe['aggregate_dx'](data,100,120,1000)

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
