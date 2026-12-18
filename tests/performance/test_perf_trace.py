import csv
import json
from pathlib import Path
import runpy
import tempfile
import unittest

trace = runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/perf_trace.py'))


def stream(rows):
    return ['PERF_SESSION version=1 frequency=1000 pid=42',
            *(r+f' tid=2 event_qpc={i+1}' for i,r in enumerate(rows)),
            f'PERF_END_SESSION written={len(rows)} dropped=0']


class TraceTest(unittest.TestCase):
    def test_chase_check_flags_mismatches_and_missing_results(self):
        counts = trace['parse'](stream(['PERF_CUT_CHECK equal=1', 'PERF_CUT_CHECK equal=0',
                                        'PERF_CUT_CHECK nodes=4']))[-1]
        self.assertEqual(counts['CUT_MISMATCH'], 2)

    def test_queued_host_delayed_gpu_and_cluster(self):
        lines = [
            'PERF_CPU frame=9 tick=5 qpc=90 begin_qpc=70 frequency=1000',
            'PERF_CPU frame=10 tick=5 qpc=110 begin_qpc=91 frequency=1000',
            'PERF_DX11_DETAIL frame=22 qpc=100 interval_ms=19',
            'PERF_DRAW frame=22 qpc=100 host_frame=9',
            'PERF_RES frame=22 qpc=100 vram_bytes=-1 largest_name=foo',
            'PERF_DX11_DETAIL frame=23 qpc=110 interval_ms=10',
            'PERF_DX11_DETAIL frame=24 qpc=122 interval_ms=12',
            'PERF_GPU frame=23 qpc=107 status=busy',
            'PERF_GPU frame=22 qpc=99 status=ok frame_ms=4.2',
        ]
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            summary = trace['analyze'](stream(lines), out, radius=1)
            self.assertEqual(summary['GpuStatus'], {'busy': 1, 'ok': 1, 'missing': 1})
            self.assertEqual(summary['frame_ms'], 4.2)
            self.assertEqual(summary['CpuLinked'], 1)
            cluster = json.loads((out/'slowframes.json').read_text())
            self.assertEqual(cluster['frames'], [23, 24])
            self.assertEqual(len(cluster['context']), 3)
            with (out/'trace-frames.csv').open() as f:
                row = next(csv.DictReader(f))
            self.assertEqual(row['cpu_frame'], '9')
            self.assertEqual(row['res_vram_bytes'], '-1')
            self.assertFalse((out/'frames.csv').exists())

    def test_bad_records(self):
        event = 'PERF_GPU frame=1 qpc=5 status=busy'
        for bad in (stream([event,event]), stream([event])[:-1],
                    stream(['PERF_CPU frame=12 begin_qpc=23 qpc=22 frequency=1']),
                    stream([])[:-1]+['PERF_END_SESSION written=0 dropped=1']):
            with self.assertRaises(ValueError):
                trace['parse'](bad)
        with self.assertRaises(ValueError):
            trace['parse'](stream([]),pid=1)
        with self.assertRaises(ValueError):
            trace['join'](*trace['parse'](stream(['PERF_DRAW frame=4 qpc=9',
                         'PERF_DX11_DETAIL frame=4 qpc=10']))[:2], 0, 12)

    def test_no_silent_fallback_to_adjacent_cpu(self):
        rows = trace['join'](*trace['parse'](stream([
            'PERF_CPU frame=7 begin_qpc=1 qpc=8 frequency=1',
            'PERF_DX11_DETAIL frame=7 qpc=5',
            'PERF_DX11_DETAIL frame=8 qpc=6']))[:2], 5, 6)
        self.assertEqual(len(rows), 1)
        self.assertNotIn('cpu_frame', rows[0])

    def test_map_residency_and_thread_overlap(self):
        lines = stream([
            'PERF_CPU frame=9 begin_qpc=1 qpc=10 frequency=1000',
            'PERF_MAP generation=1 name=a',
            'PERF_ASSET request=materials/example a.vtf	resolved=addon x.vpk/example a.vtf',
            'PERF_RESOURCE frame=1 id=7 op=create kind=texture bytes=32 name=example_a',
            'PERF_RESOURCE frame=1 id=7 op=upload kind=texture bytes=12 name=example_a',
            'PERF_MAP generation=2 name=b',
            'PERF_RESOURCE frame=2 id=7 op=release kind=texture bytes=32 name=example_a',
            'PERF_WAIT begin_qpc=7 end_qpc=13 kind=event',
            'PERF_SIM bot_n=23 path_ms=4 repath_ms=7 astar_n=2 astar_ms=6',
            'PERF_CPU frame=10 begin_qpc=11 qpc=14 frequency=1000'])
        host, _, events, ledger, _ = trace['parse'](lines)
        self.assertEqual(ledger.items[7]['survived_to'],2)
        self.assertEqual(ledger.items[7]['source'],'addon x.vpk/example a.vtf')
        self.assertEqual(ledger.items[7]['uploaded_bytes'],12)
        self.assertEqual(ledger.changes[1]['inherited_bytes'],32)
        with tempfile.TemporaryDirectory() as tmp:
            trace['timeline'](host,events,Path(tmp))
        self.assertEqual([r['wait_thread_ms'] for r in host],[3,2])
        self.assertEqual(host[0]['sim_bot_n'],23)
        self.assertEqual([host[0]['sim_'+k] for k in ('path_ms','repath_ms','astar_n','astar_ms')], [4,7,2,6])
