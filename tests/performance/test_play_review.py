"""Interactive capture fixtures use the real stream header, trailer and PresentMon v2 clock."""

import csv
import json
from pathlib import Path
import runpy
import tempfile
import unittest

script = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/play_review.py'))
review = script['review']


class InteractiveReview(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.lines = []
        self.pm = [
            'ProcessID,TimeInQPC,SwapChainAddress,MsBetweenPresents,MsCPUBusy,MsGPUBusy,MsInPresentAPI'
        ]
        self.q = 1000
        self.event('PLAY_MODE deep=0 tracy=0')

    def event(self, text, tid=11):
        self.lines.append(f'PERF_{text} tid={tid} event_qpc={self.q}')

    def frame(self, i, ms=5, status='ok', focus=1, menu=0, threaded=0, name='test'):
        lo = self.q
        self.q += ms
        f = i + 101
        self.event(
            f'PLAY frame={i} begin={lo} end={self.q} tick={i // 2} map={name} '
            f'active=1 focus={focus} menu={menu} paused=0 loading=0 infected=21 combat=1 '
            f'flashlight=0 queue=0 threaded={threaded} frame_ms={ms} '
            f'sim_ms=1 client_ms=1 render_ms={ms - 4} wait_ms=1 cldll_ms=0 input_ms=0 sound_ms=0'
        )
        self.event(f'DRAW frame={f} host_frame={i} qpc={self.q} begin_qpc={self.q - 2} end_qpc={self.q}', 22)
        self.event(
            f'STAGE frame={f} qpc={self.q} world_draws=5 flashlight_draws=1 postcomposite_triangles=70'
        )
        if status:
            self.event(f'GPU frame={f} qpc={self.q - 2} status={status} frame_ms=2 flashlight_ms=0.1')
        self.pm.append(f'42,{self.q - 1},0xab,{ms},4,NA,1')

    def save(self, dropped=0, footer=True, pm=True):
        text = ['PERF_SESSION pid=42 version=1 frequency=1000', *self.lines]
        if footer:
            text.append(f'PERF_END_SESSION written={len(self.lines)} dropped={dropped}')
        (self.root / 'events.log').write_text('\n'.join(text) + '\n', encoding='utf8')
        if pm:
            (self.root / 'frames.csv').write_text('\n'.join(self.pm) + '\n', encoding='utf8')

    def rows(self):
        with (self.root / 'play-frames.csv').open(encoding='utf8', newline='') as f:
            return list(csv.DictReader(f))

    def test_async_gpu_workload_and_slow_cohort(self):
        for n in range(11):
            self.frame(n)
        self.frame(11, 22, None)
        self.frame(12, 33, 'disjoint', threaded=1)
        self.event('GPU frame=112 qpc=1075 status=ok frame_ms=3 flashlight_ms=0.2')
        self.save()
        s = review(self.root)
        self.assertEqual(s['issues'], {})
        self.assertEqual(s['present']['count'], 12)
        self.assertEqual(s['present']['low1_fps'], 30.3)
        self.assertEqual(s['gpu_status'], {'ok': 12, 'disjoint': 1})
        self.assertEqual(
            s['windows'], [dict(begin_qpc=1000, end_qpc=self.q, triggers=2, worst=12, peak_ms=33)]
        )
        self.assertEqual(s['worst'][0]['delta_ms']['render_ms'], 28)
        self.assertEqual(s['worst'][0]['unexplained_ms'], 2)
        self.assertEqual(s['worst'][1]['unexplained_ms'], 1)
        rows = self.rows()
        self.assertEqual(rows[11]['gpu_flashlight_ms'], '0.2')
        self.assertEqual(rows[11]['draws'], '6')
        self.assertEqual(rows[11]['composite_triangles'], '70')
        self.assertEqual(rows[12]['gpu_frame_ms'], '')
        self.assertEqual(rows[11]['pm_gpu_ms'], '')
        self.assertEqual(json.loads((self.root / 'slowframes.json').read_text())['windows'], s['windows'])

    def test_focus_menus_gaps_and_chain_transition(self):
        self.frame(0, 80, focus=0)
        self.frame(1, 90, menu=1)
        self.frame(2)
        self.frame(3)
        self.pm[-1] = self.pm[-1].replace('0xab', '0xbb')
        self.frame(5)
        self.frame(6)
        self.save()
        s = review(self.root)
        self.assertEqual(s['states'], {'menu': 1, 'background': 1, 'play': 4})
        self.assertEqual(s['present']['count'], 1)
        self.assertNotIn('average_fps', s['host'])
        self.assertEqual(s['segments'][0]['present']['average_fps'], 200.0)
        self.assertFalse(s['windows'])

    def test_real_queue_delay_and_disjoint_tick_identity(self):
        self.frame(7, 20, status=None)
        first_draw, first_stage = self.lines[-2:]
        self.lines = self.lines[:-2]
        self.event('SIM tick=744 frame=88 physics_ms=2.5')
        self.event('CLIENT tick=5 frame=4 bone_ms=0.25')
        self.q += 4
        self.event('PLAY frame=8 begin=1020 end=1024 tick=7 map=test active=1 focus=1 menu=0 '
                   'paused=0 loading=0 frame_ms=4')
        self.lines.extend([first_draw, first_stage])
        self.event('GPU frame=108 qpc=1018 status=ok frame_ms=2')
        self.save()
        s = review(self.root)
        self.assertEqual(s['gpu_status'], {'ok': 1, 'unlinked': 1})
        first, second = self.rows()
        self.assertEqual(first['render_frame'], '108')
        self.assertEqual(first['client_bone_ms'], '0.25')
        self.assertEqual(first['sim_physics_ms'], '2.5')
        self.assertEqual(second['render_frame'], '')
        self.assertEqual(second['unexplained_ms'], '')

    def test_loss_unknown_and_foreign_data(self):
        self.frame(0)
        self.pm.insert(1, '17,1004,x,8,8,2,0')
        self.pm.append('42,1005,0xbb,8,8,2,0')
        self.frame(1, 25, status=None)
        self.save(dropped=2)
        s = review(self.root)
        self.assertEqual(s['issues']['dropped_events'], 2)
        self.assertEqual(s['issues']['ambiguous_present'], 1)
        self.assertEqual(s['issues']['foreign_pid'], 1)
        self.assertEqual(s['gpu_status']['missing'], 1)
        self.assertNotIn('present_ms', s['worst'][0])
        self.assertEqual(s['worst'][0]['delta_ms'], {})
        self.save(footer=False)
        self.assertEqual(review(self.root)['issues']['incomplete_stream'], 1)

    def test_sustained_slow_without_present_and_separate_windows(self):
        for i in range(5):
            self.frame(i, 10)
        self.q += 10000
        self.frame(5, 30, name='<x>')
        self.save(pm=False)
        s = review(self.root)
        self.assertEqual(len(s['windows']), 2)
        self.assertEqual(s['windows'][0]['end_qpc'], 4050)
        self.assertEqual(s['windows'][1]['begin_qpc'], 6050)
        self.assertEqual(s['present']['count'], 0)
        self.assertIn('&lt;x&gt;', (self.root / 'review.html').read_text(encoding='utf8'))

    def test_tracy_grouped_by_source_and_symbols(self):
        self.frame(4, 20)
        self.save()
        (self.root / 'run.json').write_text('{"pid":42,"mode":"deep","loss":3}')
        (self.root / 'markers.csv').write_text('MessageName,total_ns\nPlay.Frame.4,28000000\n')
        (self.root / 'symbols.csv').write_text('Module,Matched\nengine,False\n')
        (self.root / 'zones.csv').write_text(
            'name,src_file,src_line,ns_since_start,exec_time_ns,thread,value\n'
            'Client.Anim,a.cpp,13,12000000,5000000,11,\n'
            'Host.Frame,h.cpp,20,8000000,20000000,11,\n'
            'Sim.Tick,s.cpp,60,12000000,2000000,12,\n'
            'Next,x.cpp,47,28000000,3000000,11,\n'
        )
        s = review(self.root)
        self.assertEqual(s['issues']['etw_loss'], 3)
        self.assertEqual(s['issues']['unmatched_symbols'], 1)
        self.assertEqual(len(s['tracy']), 2)
        main = s['tracy'][0]['roots'][0]
        self.assertEqual(main['self_ns'], 15000000)
        self.assertEqual(main['children'][0]['name'], 'Client.Anim')
        self.assertIn('a.cpp:13', (self.root / 'review.html').read_text(encoding='utf8'))

    def test_session_mismatch_or_missing_play_rejected(self):
        self.save()
        with self.assertRaisesRegex(ValueError, 'missing PERF_PLAY'):
            review(self.root)
        (self.root / 'run.json').write_text('{"pid":19}')
        with self.assertRaisesRegex(ValueError, 'disagree'):
            review(self.root)


if __name__ == '__main__':
    unittest.main()
