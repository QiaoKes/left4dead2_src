"""Offline evidence checks for scripts/compare-lighting.py. No client or installed assets."""
from pathlib import Path
import runpy
import tempfile
import unittest

import numpy as np
from PIL import Image


suite = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/compare-lighting.py'))
A, B = '0123456789', 'abcdef1234'


class LightingCompare(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name).resolve()
        self.folder = self.root / ('lighting_sources-vis_' + A)
        self.folder.mkdir()
        (self.folder / 'empty').mkdir()
        self.args = (f'-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -novid '
                     f'-nojoy -nobreakpad -testscript vis_{A}.txt -condebug -perfbackground -dx11stats '
                     f'-dx11quality 3 -nomouse -dx11smaa 0 -pbrpackroot "{self.folder / "empty"}" '
                     f'{suite["HIGH"]} +sv_lan 1')
        self.game = ('ShaderAPI: connected shaderapidx11.dll\nDX11: first Present succeeded (1280x720)\n'
                     'DX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1 smaa=0\n')
        static = suite['STATIC']
        self.script = '\n'.join(['map c1m2_streets coop', 'mat_force_tonemap_scale 1', 'jpeg light_before 100',
                                 'ent_fire point_source TurnOn', 'jpeg light_point 100',
                                 'ent_fire point_source TurnOff', 'jpeg light_off 100', 'impulse 100',
                                 'jpeg light_toggle 100', 'mat_force_tonemap_scale 0', '// MOTION', 'echo LIGHTING_SOURCES_END'])
        self.script = self.script.replace('jpeg ', f'getpos\njpeg vis_{A}_')
        log = ['Map: c1m2_streets', 'DX11: sampled flashlight shadow depth 512x512, filter 3.0 area=1',
               'DX11_SCENE frame=2 size=1280x720 mode=0 history=0', 'RECEIVER models/survivors/survivor_gambler.mdl']
        for i, name in enumerate(static):
            if i == 1:
                log.append('POINT_SOURCE true')
            log += ['setpos 2300 4890 506;setang 6 -90 0', f"Wrote 'screenshots/vis_{A}_{name}.jpg'"]
        self.log = '\n'.join(log+['LIGHTING_SOURCES_END '])
        self.manifest = 'Algorithm,Hash,Path\n' + ''.join(f'SHA256,{"a"*64},{k}\n' for k in sorted(suite['MODULES']))
        for file, text in [('console.log', self.log), ('game.log', self.game), ('scenario.txt', self.script),
                           ('exit.txt', '0'), ('hashes.csv', self.manifest), ('args.txt', self.args)]:
            self.write(file, text)
        for name in static:
            (self.folder / (name+'.jpg')).touch()

    def write(self, name, text):
        (self.folder / name).write_text(text, encoding='utf-8')

    def capture(self):
        return suite['capture'](A, self.root)

    def test_nonempty_root_and_unsafe_args(self):
        for suffix in (' -dx11smaa 0', ' -dx11ssgi 0', ' -vpk changed', ' -dx11legacyshadowfilter'):
            self.write('args.txt', self.args+suffix)
            with self.assertRaises(ValueError):
                self.capture()
        self.write('args.txt', self.args.replace('empty"', 'outside"'))
        with self.assertRaises(ValueError):
            self.capture()
        self.write('args.txt', self.args)
        (self.folder / 'empty/materials.kv').touch()
        with self.assertRaises(ValueError):
            self.capture()

    def test_missing_duplicate_or_wrong_modules(self):
        for change in (self.manifest.replace('engine.dll', 'extra.dll'),
                       self.manifest.replace('a'*64, 'a'*63), self.manifest.replace('SHA256', 'MD5'),
                       self.manifest+f'SHA256,{"a"*64},engine.dll\n'):
            self.write('hashes.csv', change)
            with self.assertRaises(ValueError):
                self.capture()

    def test_rejects_mismatched_build_scenario_and_mixed_switches(self):
        a = self.capture()
        b = dict(a, run=B, cfg=dict(a['cfg'], omit='ssgi'))
        self.assertEqual(suite['pair'](a, b), 'ssgi')
        for changed in (dict(script=a['script']+'\nTest_Wait 1'), dict(before='changed'),
                        dict(hashes=dict(a['hashes'], **{'client.dll': 'b'*64})),
                        dict(cfg=dict(b['cfg'], quality=0)), dict(cfg=dict(b['cfg'], sceneView=5)),
                        dict(cfg=dict(a['cfg'], highInputs=False)), dict(cfg=a['cfg'])):
            with self.assertRaises(ValueError):
                suite['pair'](a, dict(b, **changed))
        with self.assertRaises(ValueError):
            suite['pair'](b, dict(a, cfg=dict(a['cfg'], omit='shadowfilter')))

    def test_viewer_keeps_original_frames_and_requires_matching_inputs(self):
        a = self.capture()
        b = dict(a, run=B, folder=self.root / ('lighting_sources-vis_' + B),
                 cfg=dict(a['cfg'], omit='shadowfilter'))
        page = suite['viewer'](a, b).read_text(encoding='utf-8')
        for run in (A, B):
            for frame in suite['STATIC']:
                self.assertIn(f'lighting_sources-vis_{run}/{frame}.jpg', page)
        with self.assertRaises(ValueError):
            suite['viewer'](a, dict(b, script='changed'))

    def test_requires_marker_backend_real_camera_and_correct_order(self):
        for file, old, changes in (
            ('exit.txt', '0', [('0', '1')]),
            ('game.log', self.game, [('shaderapidx11', 'shaderapidx9'), ('smaa=0', 'smaa=1'), ('ssgi=1', 'ssgi=0')]),
            ('console.log', self.log, [('LIGHTING_SOURCES_END', ''), ('4890', '4891'), ('-90', '-90.1'),
                                      ('POINT_SOURCE true', 'POINT_SOURCE false'), ('RECEIVER', 'WRONG'),
                                      ('area=1', 'area=0'), ('light_before', 'light_point'), ('mode=0', 'mode=5'),
                                      ('LIGHTING_SOURCES_END', 'DX11_PBR draw=wrong\nLIGHTING_SOURCES_END')]),
            ('scenario.txt', self.script, [('tonemap_scale 1', 'tonemap_scale 0'), ('TurnOff', 'TurnOn'),
                                           ('// MOTION', ''), ('getpos', ''), (f'vis_{A}_', '')])
        ):
            for pattern, replacement in changes:
                self.write(file, old.replace(pattern, replacement))
                with self.subTest(change=pattern), self.assertRaises(ValueError):
                    self.capture()
            self.write(file, old)

    def test_trace_toggles_and_diagnostic_are_verified(self):
        for flag, key, before, after in (('-dx11ssgi 0', 'ssgi', 'ssgi=1', 'ssgi=0'),
                                         ('-dx11legacyshadowfilter', 'shadowfilter', 'area=1', 'area=0'),
                                         ('-dx11scene 5', '', 'mode=0', 'mode=5')):
            self.write('args.txt', self.args.replace('+gpu_level', flag+' +gpu_level'))
            self.write('game.log', self.game.replace(before, after))
            self.write('console.log', self.log.replace(before, after))
            cfg = self.capture()['cfg']
            self.assertEqual(cfg['omit'], key)
            self.assertEqual(cfg['sceneView'], 0 if key else 5)

    def test_old_flash_label_and_returns(self):
        old = suite['inspect'](self.script.replace('light_toggle', 'light_flash'),
                               self.log.replace('light_toggle', 'light_flash'), A)
        self.assertEqual(old[1], self.capture()['script'])
        self.assertEqual(old[2]['light_toggle'], 'light_flash')
        script, log = [], []
        for i, name in enumerate(suite['TURN']):
            script += ['getpos', f'jpeg vis_{A}_{name} 100']
            log += [f'setpos 2300 4890 506;setang 6 {-90+min(i,12-i)} 0', f"Wrote 'screenshots/vis_{A}_{name}.jpg'"]
        arc = self.script.replace('// MOTION', '\n'.join(script))
        trace = self.log.replace('LIGHTING_SOURCES_END', '\n'.join(log+['LIGHTING_SOURCES_END']))
        self.assertEqual(len(suite['inspect'](arc, trace, A)[3]), 17)
        with self.assertRaises(ValueError):
            suite['inspect'](arc, trace.replace('-84 0', '-83 0'), A)

    def test_jpeg_and_signed_rgb_differences(self):
        first = np.array([[[255, 255, 255], [0, 0, 0]]], dtype=np.uint8)
        self.assertEqual(suite['difference'](first, first[:, ::-1]), dict(rgbMAD=255, peak=255, changedPixels=2))
        for name, value in zip(suite['STATIC'], (10, 100, 11, 5)):
            Image.new('RGB', (1280, 720), (value,)*3).save(self.folder / (name+'.jpg'), quality=100)
        result = suite['summary'](self.capture())
        self.assertEqual(result['pointGainRGB'], [90]*3)
        self.assertEqual(result['offResidual']['rgbMAD'], 1)
        Image.new('RGB', (32, 32)).save(self.folder / 'light_point.jpg')
        with self.assertRaises(ValueError):
            suite['summary'](self.capture())

    def test_block_means_exclude_bottom_strip_and_average_before_subtraction(self):
        for scale in (1, 2):
            first = np.zeros((720*scale, 1280*scale, 3), dtype=np.uint8)
            second = first.copy()
            second[::2] = 10
            second[600*scale:] = 255
            self.assertEqual(suite['block_delta'](first, second), dict(median=5, p95=5, p99=5))


if __name__ == '__main__':
    unittest.main()
