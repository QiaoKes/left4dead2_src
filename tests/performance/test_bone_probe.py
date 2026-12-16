import csv
import runpy
import tempfile
import unittest
from pathlib import Path

summarize = runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/bone-probe.py'))['summarize']


class BoneProbe(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.folder = Path(t.name)
        (self.folder/'run.json').write_text('{"Frequency":1000}', encoding='utf8')
        (self.folder/'console.log').write_text(
            'PERF_PHASE phase=1 qpc=10 frame=5\nPERF_PHASE phase=2 qpc=100 frame=15\n'
            'PERF_PHASE phase=0 qpc=200 frame=25\n', encoding='utf8')
        self.data = (
            'qpc,frame,entity,model,source,mask,readable,result,reset,total,blend,ik,matrix\n'
            '10,5,1,1,unknown,1,1,hit,none,1,0,0,0\n'
            '100,15,1,1,shadow,1,0,rebuild,changed,8,3,2,1\n'
            '110,15,1,1,model,3,1,rebuild,none,6,2,1,1\n'
            '120,15,1,1,attachment,3,3,hit,none,1,0,0,0\n'
            '121,15,2,1,unknown,1,0,rebuild,rewind,4,1,1,1\n'
            '140,16,1,1,merge,1,0,rebuild,invalid_or_initial,5,1,1,1\n'
            '141,16,1,2,merge,1,0,rebuild,invalid_or_initial,5,1,1,1\n'
            '151,17,3,2,unknown,1,0,contended,none,1,0,0,0\n'
            '200,25,1,1,model,3,3,hit,none,1,0,0,0\n'
            'model,1,"a,b.mdl"\nmodel,2,"other.mdl"\nend,9\n')

    def test_repeated_rebuilds_and_phase_bounds(self):
        (self.folder/'bones.csv').write_text(self.data, encoding='utf8')
        result = summarize(self.folder)
        self.assertEqual(result['before']['requests'], 1)
        horde = result['horde']
        self.assertEqual(horde['requests'], 7)
        self.assertEqual(horde['rebuild'], 5)
        self.assertEqual(horde['repeat'], 1)
        self.assertEqual(horde['repeatMsPerFrame'], 0.6)
        self.assertEqual(horde['maskOverlap'], 0.375)
        self.assertEqual(horde['sources']['model']['extend'], 1)
        self.assertEqual(horde['sources']['unknown']['contended'], 1)
        self.assertEqual(horde['sources']['shadow']['blendMsPerFrame'], 0.3)
        with (self.folder/'bone-models.csv').open(encoding='utf-8-sig') as f:
            self.assertEqual(next(csv.DictReader(f))['name'], 'a,b.mdl')

    def test_reject_truncated_capture_or_invalid_clock(self):
        for data in [self.data.split('end,')[0], self.data.replace('end,9','end,0'),
                     self.data.replace('8,3,2,1','4,3,2,1')]:
            (self.folder/'bones.csv').write_text(data, encoding='utf8')
            with self.assertRaises(ValueError):
                summarize(self.folder)
