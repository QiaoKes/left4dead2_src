"""Offline fixtures for review-lighting.py. No game or build required."""
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import re
import runpy
import sys
import tempfile
import unittest
from unittest.mock import patch

import numpy as np
from PIL import Image


ROOT = Path(__file__).resolve().parents[2]
with patch.object(sys, 'path', [str(ROOT), *sys.path]):
    suite = runpy.run_path(str(ROOT/'scripts/review-lighting.py'))


def jpeg(value, fmt='JPEG'):
    buf = BytesIO()
    Image.new('RGB', (1280,720), (value,)*3).save(buf, fmt)
    return buf.getvalue()


class LightingReview(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.low, self.high, self.out = root/'q0', root/'q3', root/'result'
        data = jpeg(100)
        for q,folder in [(0,self.low), (3,self.high)]:
            manifest = dict(schema=1, quality=q, size='1280x720', build='a'*64, maps=[])
            keys = list(suite['COMMON'])
            if q:
                keys += [p+k for k in suite['EFFECTS'] for p in ('no_', 'restore_')]
            for name,camera in suite['CAMERAS'].items():
                (folder/name).mkdir(parents=True)
                scene = dict(name=name, frames={}, poses={}, sha256={})
                for key in keys:
                    pose = [*camera,6,-90,0]
                    if key in ('slide','turn'):
                        pose[0] += 12
                    if key == 'turn':
                        pose[4] += 15
                    if key == 'cut':
                        pose[4] = 90
                    path = name+'/'+key+'.jpg'
                    (folder/path).write_bytes(data)
                    scene['frames'][key] = path
                    scene['poses'][key] = pose
                    scene['sha256'][key] = sha256(data).hexdigest()
                manifest['maps'].append(scene)
            self.write(folder,manifest)
        self.manifest = manifest

    def write(self,folder,manifest):
        (folder/'review.json').write_text(json.dumps(manifest),encoding='utf-8')

    def test_review_without_response_is_pending(self):
        report = suite['review'](self.low,self.high,self.out)
        self.assertEqual(json.loads((self.out/'results.json').read_text(encoding='utf-8')),report)
        self.assertEqual(report['visual_verdict'],'pending')
        self.assertEqual(report['hard_errors'],[])
        self.assertEqual(len(report['maps']),2)
        for scene in report['maps']:
            self.assertTrue(scene['runs']['3']['warnings'])
            self.assertEqual(len(scene['comparisons']),15)
            self.assertEqual(sum(row['motion'] for row in scene['comparisons']),3)
            for row in scene['comparisons']:
                if row['motion']:
                    self.assertNotIn('mae',row)
                elif row['left'][1].startswith('no_'):
                    self.assertTrue(row['warnings'])
                    self.assertEqual(row['restore']['mae'],0)
        html = (self.out/'report.html').read_text(encoding='utf-8')
        self.assertIn('视觉待复核',html)
        for item in re.findall(r'(?:href|src)="([^"]+)"',html):
            self.assertTrue((self.out/item).is_file(),item)
        with self.assertRaisesRegex(ValueError,'new output'):
            suite['review'](self.low,self.high,self.out)

    def test_invalid_evidence(self):
        for mutate in [
            lambda m: m.update(build='f'*64),
            lambda m: m.update(size='2560x1440'),
            lambda m: m.update(quality=0),
            lambda m: m['maps'].pop(),
            lambda m: m['maps'][0]['poses']['point'].__setitem__(0,1),
            lambda m: m['maps'][0]['poses']['turn'].__setitem__(4,-90),
            lambda m: m['maps'][0]['frames'].pop('restore_ssr'),
            lambda m: m['maps'][0]['frames'].update(base='../other.jpg'),
            lambda m: m['maps'][0]['sha256'].update(base='f'*64),
        ]:
            with self.subTest(line=mutate.__code__.co_firstlineno):
                changed = json.loads(json.dumps(self.manifest))
                mutate(changed)
                self.write(self.high,changed)
                with self.assertRaises(ValueError):
                    suite['review'](self.low,self.high,self.out)
                self.assertFalse(self.out.exists())

    def test_wrong_capture_format(self):
        data = jpeg(50,'PNG')
        scene = self.manifest['maps'][0]
        scene['sha256']['base'] = sha256(data).hexdigest()
        (self.high/scene['frames']['base']).write_bytes(data)
        with self.assertRaisesRegex(ValueError,'JPEG'):
            suite['read_image'](self.high,scene,'base',(1280,720))

    def prepare_diagnostics(self,paired=False):
        low = json.loads((self.low/'review.json').read_text(encoding='utf-8'))
        low['noGrain'] = self.manifest['noGrain'] = True
        if paired:
            self.manifest['pairedDebug'] = True
        self.write(self.low,low)
        values = dict(zip((*suite['FLASH'],*suite['DEBUG']),(90,0,90,255,0,0)))
        if paired:
            for key,value in zip(suite['DEBUG'],(255,0,0)):
                values[key+'_off'] = values[key+'_restore'] = value
            values['debug_12'] = values['debug_12_restore'] = 90
        for scene in self.manifest['maps']:
            for key,value in values.items():
                path = scene['name']+'/'+key+'.jpg'
                data = jpeg(value)
                (self.high/path).write_bytes(data)
                scene['frames'][key] = path
                scene['poses'][key] = scene['poses']['return']
                scene['sha256'][key] = sha256(data).hexdigest()
            self.write(self.high,self.manifest)
            if scene == self.manifest['maps'][0]:
                with self.assertRaisesRegex(ValueError,'incomplete'):
                    suite['read_run'](self.high,3)

    def test_flash_group_and_black_frame(self):
        self.prepare_diagnostics()
        report = suite['review'](self.low,self.high,self.out)
        self.assertEqual(len(report['hard_errors']),2)
        self.assertIn('不足以定位实际覆盖',(self.out/'report.html').read_text(encoding='utf-8'))
        for scene in report['maps']:
            self.assertTrue(all(d['display_pct']==0 for d in scene['diagnostics'].values()))
            ablation, = [row for row in scene['comparisons'] if row['left'][1] == 'flash_no_shadow']
            self.assertEqual(ablation['mae'],90)
            self.assertEqual(ablation['restore']['mae'],0)
            self.assertEqual(ablation['restore_key'],'flash_restore_shadow')

    def test_paired_diagnostics_and_missing_restore(self):
        self.prepare_diagnostics(True)
        report = suite['review'](self.low,self.high,self.out)
        self.assertEqual(len(report['hard_errors']),2)
        self.assertTrue(report['pairedDebug'])
        for scene in report['maps']:
            metrics = scene['diagnostics']
            self.assertEqual(metrics['debug_12']['corrected_pct'],100)
            self.assertEqual(metrics['debug_13']['corrected_pct'],0)
        html = (self.out/'report.html').read_text(encoding='utf-8')
        for item in re.findall(r'(?:href|src)="([^"]+)"',html):
            self.assertTrue((self.out/item).is_file(),item)
        self.manifest['maps'][0]['frames'].pop('debug_12_restore')
        self.write(self.high,self.manifest)
        with self.assertRaisesRegex(ValueError,'incomplete'):
            suite['read_run'](self.high,3)

    def test_diagnostic_restore_suppresses_motion_and_wrong_direction(self):
        off = np.full((720,1280,3),100,dtype=np.uint8)
        on = off.copy()
        on[160:304,320:480] = 80
        on[320:464,640:800] = 60
        on[608:] = 0
        restored = on.copy()
        restored[320:464,640:800] = 85
        pair = suite['diagnostic_pair']
        metric = pair('debug_11',on,off,restored,'ao',self.high)
        self.assertEqual(metric['box'],[320,160,480,304])
        self.assertAlmostEqual(metric['corrected_pct'],100*90/(38*64))
        self.assertAlmostEqual(metric['raw_pct'],2*metric['corrected_pct'])
        self.assertEqual(pair('debug_13',on,off,restored,'ssr',self.high)['corrected_pct'],0)
        with Image.open(self.high/'ao.png') as image:
            self.assertEqual(image.getpixel((350,200)),160)
            self.assertEqual(image.getpixel((690,400)),0)
            self.assertEqual(image.getpixel((400,650)),0)

    def test_blank_and_clipping(self):
        frames = {k:np.full((720,1280,3),127,dtype=np.uint8) for k in suite['COMMON']}
        frames['base'].fill(0)
        frames['point'].fill(255)
        self.assertEqual(suite['summarize'](frames)['blank'],['base','point'])

    def test_local_change_and_repeat_noise(self):
        a = np.full((720,1280,3),80,dtype=np.uint8)
        b = a.copy()
        b[160:304,320:480] = 180
        b[608:,:,:] = 255
        b[:,:256,:] = 255
        delta = suite['absolute'](a,b)
        metrics = suite['pair_metrics'](a,b,np.zeros_like(delta))
        self.assertEqual(metrics['box'],[320,160,480,304])
        self.assertAlmostEqual(metrics['active_pct'],100*90/(38*64))
        self.assertAlmostEqual(metrics['mae'],100*90/(38*64))
        self.assertLess(metrics['preview_linear']['ssim'],1)
        self.assertEqual(suite['pair_metrics'](a,b,delta)['active_pct'],0)


if __name__ == '__main__':
    unittest.main()
