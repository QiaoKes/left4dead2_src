import io
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
from play_capture import SlowWindows, options, read_events


def event(t, ms=4, focus=1):
    return (f'PERF_PLAY frame={t} frame_ms={ms} active=1 focus={focus} paused=0 '
            f'loading=0 menu=0 tid=2 event_qpc={t}\n').encode()


class PlayCapture(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name)
        self.win = SlowWindows(self.out, 10)
        self.addCleanup(self.win.finish)

    def test_modes(self):
        for mode in ('light', 'deep', 'off'):
            flags = options(mode, 2560, 1440)
            self.assertNotIn('-insecure', flags)
            self.assertNotIn('-testscript', flags)
            self.assertIn('-localbaseline', flags)
            self.assertEqual('-perftrace' in flags, mode == 'deep')
            self.assertEqual('-perfplay' in flags, mode != 'off')
            self.assertEqual(flags[flags.index('+fps_max')+1], '300')

    def test_play_capture_does_not_override_material_queue_mode(self):
        script = (Path(__file__).resolve().parents[2] / 'scripts/play_capture.py').read_text(encoding='utf-8')
        source = (Path(__file__).resolve().parents[2] / 'src/videocfg/videocfg.cpp').read_text(encoding='utf-8')
        self.assertNotIn('mat_queue_mode', ' '.join(options('light', 2560, 1440)))
        self.assertIn('configData.pConfigKeys->SetInt( "setting.mat_queue_mode", -1 );', source)
        self.assertIn('m_iQueuedMode = pConfigKeys->GetInt( "setting.mat_queue_mode", -1 );',
                      (Path(__file__).resolve().parents[2] / 'src/gameui/l4d360ui/vvideo.cpp').read_text(encoding='utf-8'))

    def test_merge_overlap_no_duplicates(self):
        for t in range(1, 252):
            self.win.accept(event(t, 25 if t in (60, 121, 220) else 4))
        result = self.win.finish()
        self.assertEqual(len(result['windows']), 2)
        for w, expected in zip(result['windows'], (range(10,152),range(170,251))):
            times = [int(line.split('event_qpc=')[1]) for line in (self.out/w['file']).read_text().splitlines()]
            self.assertEqual(times, list(expected))

    def test_inactive_and_sustained(self):
        self.win.accept(event(1, 80, focus=0))
        self.assertIsNone(self.win.first_play)
        for i in range(2,6):
            self.win.accept(event(i, 10))
        self.assertFalse(self.win.windows)
        self.assertEqual(self.win.first_play, 2)
        self.win.accept(event(6, 10))
        self.assertEqual(self.win.windows[0]['trigger'], 6)

    def test_bounded_and_partial(self):
        cap = SlowWindows(self.out, 100, memory=150, budget=128)
        stream = io.BytesIO(event(1)+event(2)+event(3, 39)[:-1])
        state = {}
        self.assertFalse(read_events(stream, state, cap))
        self.assertEqual(stream.tell(), len(event(1)+event(2)))
        self.assertFalse(cap.windows)
        stream = io.BytesIO(event(3, 39)+b'PERF_END_SESSION written=3 dropped=0\n')
        self.assertTrue(read_events(stream, state, cap))
        result = cap.finish()
        self.assertGreater(result['memory_evictions'], 0)
        self.assertGreater(result['disk_drops'], 0)
        self.assertLessEqual((self.out/'window-0000.log').stat().st_size, 128)
