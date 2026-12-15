import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image

spec = importlib.util.spec_from_file_location('review_campaign', Path(__file__).resolve().parents[2]/'scripts/review-campaign.py')
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)


class CampaignReviewTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.out = self.root/'results'
        self.routes = [['c1m1_hotel'], ['c2m1_highway']]
        self.folders = []
        self.reports = {}
        for i, (name,) in enumerate(self.routes, 1):
            folder = self.root/f'campaign-visual-test-c{i}'
            self.folders.append(folder)
            (folder/name).mkdir(parents=True)
            poses = dict(spawn=[0, 0, 0, 0, 170, 0], settled=[8, 0, 0, 0, -110, 0])
            report = dict(id=f'cv_{i:010d}', quality=0, size='1280x720', devices=[dict(frames=30, submitted=500)], results=[dict(map=name, poses=poses)])
            self.reports[folder.resolve()] = report
            (folder/'report.json').write_text(json.dumps(report))
            (folder/'hashes.csv').write_text('Algorithm,Hash,Path\nSHA256,'+'a'*64+',bin/client.dll')
            (folder/'pid.txt').write_text('42')
            (folder/'console.log').write_text('DX11: 300 Present intervals p50=6.75 p99=18.00 ms, local VRAM=240 MiB')
            (folder/'load.csv').write_text('ProcessId,Qpc,Seconds,'+','.join(tool.METRICS)+'\n'
                                           '42,19,1,20,,40,50,60,70\n42,29,1,10,33,30,40,50,60\n')
            for frame, color in [('spawn', 'blue'), ('settled', 'gray')]:
                Image.new('RGB', (1280, 720), color).save(folder/name/(frame+'.jpg'))

    def review(self):
        def verify(cmd, folder, session, quality, size, *route):
            self.assertEqual((cmd, quality), ('verifyQuick', str(self.reports[folder]['quality'])))
            self.assertEqual(route, (self.reports[folder]['results'][0]['map'],))
            return self.reports[folder]
        with patch.object(tool, 'node', side_effect=verify):
            result = tool.review('test', self.out, self.routes, self.root)
        self.assertEqual(json.loads((self.out/'report.json').read_text(encoding='utf-8')), result)
        return result

    def test_complete_and_partial(self):
        result = self.review()
        self.assertTrue(result['ok'])
        self.assertEqual(result['peaks']['CpuPercent'], 20)
        self.assertEqual(result['peaks']['Busiest3DPercent'], 33)
        self.assertEqual(result['campaigns'][0]['maps'][0]['motion']['yaw'], 80)
        self.assertIn('c2m1_highway_spawn.jpg', (self.out/'report.html').read_text(encoding='utf-8'))
        (self.folders[0]/'report.json').unlink()
        result = self.review()
        self.assertFalse(result['ok'])
        self.assertEqual(result['checked'], 1)

    def test_mixed_quality_fails(self):
        for folder, report in self.reports.items():
            report['quality'] = 3
            (folder/'report.json').write_text(json.dumps(report))
        self.assertTrue(self.review()['ok'])
        folder = self.folders[0].resolve()
        self.reports[folder]['quality'] = 0
        (folder/'report.json').write_text(json.dumps(self.reports[folder]))
        self.assertFalse(self.review()['ok'])

    def test_mixed_modules_and_modified_report(self):
        (self.folders[1]/'hashes.csv').write_text('Algorithm,Hash,Path\nSHA256,'+'b'*64+',bin/client.dll')
        self.assertFalse(self.review()['ok'])
        path = self.folders[0]/'report.json'
        path.write_text(path.read_text().replace('hotel', 'other'))
        self.assertEqual(self.review()['checked'], 1)

    def test_present_windows_are_kept_separate(self):
        path = self.folders[0]/'console.log'
        path.write_text(path.read_text()+'\nDX11: 300 Present intervals p50=8.00 p99=22.30 ms, local VRAM=241 MiB')
        rows = self.review()['campaigns'][0]['present']
        self.assertEqual([row['p99_ms'] for row in rows], [18,22.3])
        path.write_text(path.read_text().replace('22.30','1.20'))
        self.assertFalse(self.review()['ok'])

    def test_missing_gpu_wrong_pid_and_nonfinite(self):
        csv = self.folders[0]/'load.csv'
        before = csv.read_text()
        for old, value in [(',33,', ',,'), ('42,19', '43,19'), (',20,', ',nan,')]:
            csv.write_text(before.replace(old, value))
            self.assertFalse(self.review()['ok'])

    def test_black_white_wrong_size_and_invalid_jpeg(self):
        path = self.folders[0]/'c1m1_hotel/spawn.jpg'
        for size, color in [((1280, 720), 'black'), ((1280, 720), 'white'), ((800, 600), 'blue')]:
            Image.new('RGB', size, color).save(path)
            self.assertFalse(self.review()['ok'])
        path.write_bytes(b'\xff\xd8xx\xff\xd9')
        self.assertFalse(self.review()['ok'])

    def test_magenta_and_blocked_movement_are_warnings(self):
        folder = self.folders[0]
        Image.new('RGB', (1280, 720), 'magenta').save(folder/'c1m1_hotel/spawn.jpg')
        report = self.reports[folder.resolve()]
        report['results'][0]['poses']['settled'][0] = 1
        (folder/'report.json').write_text(json.dumps(report))
        result = self.review()
        self.assertTrue(result['ok'])
        self.assertEqual(len(result['campaigns'][0]['warnings']), 2)
