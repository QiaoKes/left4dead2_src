"""QPC intersections for the material queue probe."""
import json
from pathlib import Path
import runpy
import tempfile
import unittest


audit = runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/queue-audit.py'))


def line(t, wait=1, waited=1):
    return (f'PERF_MAT_JOB dispatch_qpc={t} worker_qpc={t+3} replay_qpc={t+5} end_qpc={t+20} '
            f'wait_qpc={t+wait} joined_qpc={t+23} worker_tid=1 main_tid=2 '
            f'replay_cycles=15000 wait_cycles=0 waited={waited} lock=0\n')


class QueueAuditTests(unittest.TestCase):
    def test_tick_is_at_dispatch_and_slow_interval_has_matching_present(self):
        jobs = audit['parse_jobs'](line(100) + line(140) + line(170))
        rows = [dict(material_begin_qpc=t-1, end_qpc=t+1, tick=tick, server_ms=ms)
                for t, tick, ms in [(100, 4, 0), (140, 5, 3), (170, 5, 0)]]
        result = audit['dispatch_ticks'](rows, jobs, [110, 150, 180], 1000, 100, 200)
        self.assertEqual(result['all']['frames'], 2)
        self.assertEqual(result['slowest1pct'], dict(frames=1, ticks=1, intervalMs=40,
                                                    serverMs=3, replayMs=15, gapMs=20))
        self.assertIsNone(audit['dispatch_ticks'](rows, jobs, [110, 150, 152], 1000, 100, 200))

    def test_frame_end_includes_finished_jobs_and_excludes_locks(self):
        jobs = audit['parse_jobs'](line(100, 10) + line(130, 10, 0))
        rows = [dict(finish_qpc=t+5, render_end_qpc=t+7, material_begin_qpc=t+10,
                     end_qpc=t+25) for t in (100, 130)]
        report = audit['frame_end'](rows, jobs, 1000, 105, 155)
        self.assertEqual(report['frames'], 2)
        self.assertEqual(report['meanMs'], dict(notify=2, cleanup=3, materialOther=8.5,
                                                wait=6.5, total=20))
        jobs[0]['lock'] = 1
        with self.assertRaises(ValueError):
            audit['frame_end'](rows, jobs, 1000, 105, 155)

    def test_replay_has_no_unattributed_ticks(self):
        jobs = audit['parse_jobs'](line(100))
        record = ('PERF_REPLAY dispatch_qpc=100 commands=4 queue=1 external=2 dynamic=0 '
                  'instances=0 state=3 targets=0 copy=0 studio=1 draw=7 present=1')
        audit['attach_exclusive'](jobs, record)
        self.assertEqual(jobs[0]['exclusive']['draw'], 7)
        with self.assertRaises(ValueError):
            audit['attach_exclusive'](jobs, record.replace('draw=7', 'draw=6'))

    def test_overlap_is_union_and_wait_partition_is_exhaustive(self):
        t = 2**54 + 1
        jobs = audit['parse_jobs'](line(t))
        times = [t+7, t+10, t+17]
        overlap = audit['present_intervals']([dict(QPCTime=v, msInPresentAPI=5) for v in times], 1000)
        report = audit['phase'](jobs, times, overlap, 1000, t, t+23)
        row = report['slowestWaits'][0]
        self.assertEqual(row['wait_ms'], 22)
        self.assertEqual(row['wait_dispatch_ms'], 2)
        self.assertEqual(row['wait_acquire_ms'], 2)
        self.assertEqual(row['wait_replay_other_ms'], 4)
        self.assertEqual(row['wait_present_ms'], 11)
        self.assertEqual(row['wait_after_replay_ms'], 3)
        self.assertEqual(report['presentShareOfWait'], .5)

    def test_already_complete_and_wait_during_present(self):
        jobs = audit['parse_jobs'](line(100, 12) + line(200, 21, 0))
        times = [110, 210]
        overlap = audit['present_intervals']([dict(QPCTime=v, msInPresentAPI=15) for v in times], 1000)
        result = audit['phase'](jobs, times, overlap, 1000, 100, 250)
        self.assertEqual(result['waited'], 1)
        self.assertEqual(result['perJob']['wait_present_ms']['mean'], 4)
        self.assertEqual(result['perJob']['wait_ms']['mean'], 5.5)
        self.assertEqual(result['perJob']['present_ms']['mean'], 10)

    def test_reject_old_or_duplicated_logs(self):
        for text in ('PERF_MAT_QUEUE samples=120', line(100) + line(100), line(100, 30)):
            with self.assertRaisesRegex(ValueError, 'PERF_MAT_JOB'):
                audit['parse_jobs'](text)

    def test_phases_exclude_partial_jobs_and_report_coverage(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder/'run.json').write_text(json.dumps(dict(ClientProbe=True, GameExit=0,
                                                           LostEvents=0, Frequency=1000)))
            (folder/'summary.json').write_text(json.dumps(dict(LostFocusPolls=0, EngineFocusLosses=0,
                                                               CameraAligned=True)))
            (folder/'console.log').write_text('PERF_PHASE phase=1 qpc=100\n' + line(100) + line(1990)
                                              + 'PERF_PHASE phase=2 qpc=2000\n' + line(3000) + line(7000)
                                              + 'PERF_DRAW qpc=3010 batch_ms=5.0 passes=21\n'
                                              + 'PERF_DRAW qpc=7010 batch_ms=1.0 passes=5\n'
                                              + 'PERF_PHASE phase=0 qpc=8000\n')
            (folder/'main-chain.csv').write_text('QPCTime,msInPresentAPI\n110,1\n2005,1\n3010,1\n7010,1\n')
            results = audit['analyze'](folder)
            self.assertEqual(results['before']['jobs'], 1)
            self.assertEqual(results['first4s']['jobs'], 1)
            self.assertEqual(results['horde']['jobs'], 2)
            self.assertEqual(results['horde']['presentsInReplay'], 2)
            self.assertEqual(results['horde']['presents'], 3)
            self.assertEqual(results['first4s']['perDrawInterval']['passes'], 21)
            self.assertEqual(results['horde']['perDrawInterval']['batch_ms'], 3)
