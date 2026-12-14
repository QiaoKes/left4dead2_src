"""Synthetic RGB samples exercise the acceptance thresholds without a client."""
import runpy
import unittest
from pathlib import Path

try:
    module = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'scripts/measure-smoke-occlusion.py'))
except ModuleNotFoundError as error:
    if error.name not in ('PIL', 'numpy'):
        raise
    raise unittest.SkipTest('Install NumPy and Pillow') from error

np = module['np']
metrics = module['metrics']


class SmokeOcclusionTests(unittest.TestCase):
    def test_fast_screen_requires_timed_motion_and_both_reveals(self):
        log, hot = [], {}
        for direction, y, sign in [('out', 5092, -1), ('back', 5012, 1)]:
            for i in range(48):
                log.append(f'FAST_SCREEN {direction} {i} {i/30} {y+sign*min(8*i, 80)}')
                hot[f'fast_{direction}_{i:02}'] = .4 if i == 5 else float((i > 5) == (sign < 0))
        check = module['fast_metrics']
        trace = '\n'.join(log)
        self.assertEqual(check(trace, hot)['back']['positions'], 11)
        for bad in [trace.replace('5084', '5050'), trace.replace('back 4 ', 'back 5 '),
                    trace.replace('0.1 ', 'nan '), trace.replace('5012', '5020')]:
            with self.assertRaises(ValueError):
                check(bad, hot)
        for name, value in [('back_05', 1), ('out_06', 0), ('back_45', .6), ('out_47', 0)]:
            with self.assertRaises(ValueError):
                check(trace, {**hot, 'fast_'+name: value})

    def test_sun_control_separates_sky_and_plume(self):
        base = np.full((10, 10, 3), 160., dtype=np.float32)
        frames = {f'sun_{i}': base-20 for i in range(6)}
        frames.update(sun_clear=base, sun_enabled=base, sun_disabled=base-40,
                      sun_off=base, sun_return=base-12)
        check = module['sun_metrics']
        self.assertTrue(check(frames)['visibleSun'])
        self.assertFalse(check(dict(frames, sun_disabled=base))['visibleSun'])
        for key, value in [('sun_off', base-12), ('sun_return', base), ('sun_2', base)]:
            with self.assertRaises(ValueError):
                check({**frames, key: value})

    def setUp(self):
        self.frames = {name: [np.zeros((10, 10, 3), np.float32) for _ in range(3)] for name in module['NAMES']}
        for name in ('out_2', 'out_3', 'out_4', 'open', 'back_0', 'back_1', 'revealed', 'restored'):
            self.frames[name][0][:] = [210, 120, 50]
        for name in ('out_1', 'back_2'):
            self.frames[name][0][:, :4] = [210, 120, 50]
        self.frames['revealed'][1][:] = 12
        self.frames['restored'][2][3:, :, 0] = 20

    def test_sweep_and_ceiling_diagnostic(self):
        report = metrics(self.frames)
        self.assertEqual(report['warmFraction']['back_2'], .4)
        self.assertEqual(report['ceilingRowPixels'], {'clear': 0, 'restored': 10, 'cleared': 0})
        self.assertEqual(report['residual'], 0)
        self.assertEqual(report['activeFrames'], 15)

    def test_checks_material_winner_and_effective_depth_binding(self):
        check = module['smoke_binding']
        args = r'-dx11quality 3 -dx11traceparticles -vpk "D:\fixtures\smoke-fade-12\pak01"'
        log = '\n'.join([
            r'VPK_SOURCE file=materials\particle\smoke1\smoke1.vmt winner="D:\fixtures\smoke-fade-12\pak01_dir.vpk"',
            'DX11_PARTICLE material=particle/smoke1/smoke1 shader=Spritecard readonly=1 depthblend=1 scale=12 snapshot=1 fade=12 inverse=0 dual=0 frames=0',
            'DX11_PARTICLE material=particle/fire_burning_character/fire_env_fire shader=Spritecard readonly=1 depthblend=1 scale=16 snapshot=1 fade=16 inverse=0 dual=0 frames=1'])
        self.assertEqual(check(args, log), 12)
        for before, after in [('snapshot=1', 'snapshot=0'), ('fade=12', 'fade=24'),
                              ('smoke-fade-12', 'smoke-fade-24'), ('fade=16', 'fade=0')]:
            with self.subTest(field=before), self.assertRaises(ValueError):
                check(args, log.replace(before, after))
        with self.assertRaises(ValueError):
            check(args+' -vpk "other"', log)

    def test_side_view_needs_two_clean_controls_and_visible_recovery(self):
        check = module['side_metrics']
        black = np.zeros((12, 20, 3), np.float32)
        plume = black.copy()
        plume[3:, :, 0] = 30
        frames = dict.fromkeys(module['SIDE_NAMES'], plume)
        frames['side_clear'] = frames['side_off'] = black
        result = check(frames)
        self.assertEqual((result['activeFrames'], result['maxStep'], result['residual']), (7, 20, 0))
        for name, frame in [('side_clear', plume), ('side_restored', black), ('side_off', plume)]:
            with self.subTest(frame=name), self.assertRaises(ValueError):
                check({**frames, name: frame})

    def test_only_post_mount_reads_can_prove_legacy_precedence(self):
        check = module['smoke_binding']
        args = r'-dx11quality 3 -dx11traceparticles -readonlyaddons "D:\test\source"'
        trace = r'VPK_SOURCE file=materials\particle\smoke1\smoke1.vmt '
        stock = trace+r'winner="D:\left4dead2\pak01_dir.vpk"'
        log = '\n'.join([
            stock, r'Addons: read-only list D:\test\source\addonlist.txt, accepted=2 skipped=0',
            trace+r'winner="D:\test\source\addons\legacy.vpk"',
            trace+r'shadowed="D:\test\source\addons\candidate.vpk"',
            'DX11_PARTICLE material=particle/smoke1/smoke1 shader=Spritecard readonly=1 depthblend=1 scale=12 snapshot=1 fade=12 inverse=0 dual=0 frames=0',
            'DX11_PARTICLE material=particle/fire_burning_character/fire_env_fire shader=Spritecard readonly=1 depthblend=1 scale=16 snapshot=1 fade=16 inverse=0 dual=0 frames=1'])
        self.assertEqual(check(args, log), 12)
        for invalid in [log+'\n'+stock, log.replace('legacy.vpk', 'candidate.vpk'),
                        log.replace('accepted=2', 'accepted=1'), log.replace('shadowed=', 'ignored='),
                        log.replace('fade=12', 'fade=24')]:
            with self.assertRaises(ValueError):
                check(args, invalid)

    def test_sweep_removes_the_matching_background_and_checks_both_directions(self):
        frames = {}
        for k in module['SWEEP_NAMES']:
            frame = np.zeros((10, 20, 3), np.float32)
            frame[4:, :, 0] = 100 + int(k.split('_')[-1])
            if '_off_' not in k:
                frame += 5
            frames[k] = frame
        self.assertEqual(len(frames), 39)
        frames['sweep_back_7'][3:, :9, 0] += 20
        report = module['sweep_metrics'](frames)
        self.assertEqual(report['on']['maxStep'], 0)
        self.assertEqual(report['back']['maxStep'], 9)
        frames['sweep_back_7'] = frames['sweep_off_7']
        with self.assertRaisesRegex(ValueError, 'Missing moving smoke'):
            module['sweep_metrics'](frames)

    def test_roof_requires_bright_sky_and_visible_restored_effects(self):
        base = np.full((2, 3, 3, 3), 145, dtype=np.float32)
        frames = {f'roof_{i}': base + 10 for i in range(8)}
        frames.update(roof_clear=base, roof_off=base, roof_return=base + 12)
        check = module['roof_metrics']
        self.assertEqual(check(frames)['fire']['restored'], 12)
        for bad in [dict(roof_clear=base+5), dict(roof_return=base), dict(roof_off=base*0)]:
            with self.assertRaises(ValueError):
                check({**frames, **bad})

    def test_rejects_hidden_fire_missing_motion_or_residual(self):
        for key, replace in [('covered', 'open'), ('covered_return', 'open'), ('cleared', 'open'),
                             ('out_1', 'open'), ('back_2', 'clear'), ('restored', 'clear'), ('open', 'clear')]:
            with self.subTest(frame=key), self.assertRaises(ValueError):
                metrics({**self.frames, key: self.frames[replace]})

    def test_rejects_smoke_loss_and_non_fire_disagreement(self):
        self.frames['revealed'][1][:] = 0
        with self.assertRaisesRegex(ValueError, 'plume'):
            metrics(self.frames)
        self.frames['revealed'][1][:] = 12
        self.frames['back_4'][0][:] = 18
        with self.assertRaisesRegex(ValueError, 'Covered'):
            metrics(self.frames)


if __name__ == '__main__':
    unittest.main()
