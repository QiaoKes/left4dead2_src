"""Checks the isolated replay generator without launching the game."""
import json
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile
import unittest

scripts = Path(__file__).resolve().parents[2]/'scripts'
probe = runpy.run_path(str(scripts/'client-probe.py'))


class CrowdRoutes(unittest.TestCase):
    def test_real_motion_and_combat_are_required(self):
        points = [dict(Tick=i+1, X=x, Y=0, Shots=0, Hits=0, Light=i%2)
                  for i,x in enumerate([0,50,100,100,101])]
        summary = probe['route_summary'](points,4,'moving')
        self.assertEqual((summary['MovingIntervals'],summary['DistanceXY']), (2,101))
        with self.assertRaisesRegex(ValueError, 'combat'):
            probe['route_summary'](points,4,'combat')
        points[-1]['Shots'] = 1
        self.assertEqual(probe['route_summary'](points,4,'combat')['LightSamples'],2)
        with self.assertRaisesRegex(ValueError,'incomplete'):
            probe['route_summary'](points,5,'moving')
        with self.assertRaisesRegex(ValueError,'movement'):
            probe['route_summary'](points[-2:],1,'moving')

    def test_local_capture_keeps_authentication(self):
        script = (scripts/'measure-perf.ps1').read_text(encoding='utf-8')
        args = next(line for line in script.splitlines() if line.startswith('$gameArgs = '))
        self.assertNotIn('-insecure', args)
        self.assertIn('-localbaseline', args)
        self.assertIn('+sv_lan 1', args)

    @unittest.skipUnless(shutil.which('pwsh'), 'PowerShell 7 required')
    def test_waterfront_replays_camera_and_queue(self):
        with tempfile.TemporaryDirectory() as tmp:
            stage = Path(tmp)
            (stage/'left4dead2/testscripts').mkdir(parents=True)
            (stage/'bin').mkdir()
            (stage/'left4dead2.exe').touch()
            (stage/'bin/shaderapidx11.dll').touch()
            for queue in (0, 2, -1):
                out = stage/str(queue)
                subprocess.run(['pwsh','-NoProfile','-File',str(scripts/'measure-perf.ps1'),
                                '-Scene','waterfront','-WaterfrontQueue',str(queue),
                                '-Warmup','8','-Seconds','20','-PrepareOnly',
                                '-OutputDir',str(out),'-Stage',str(stage)], check=True,capture_output=True)
                replay = (out/'perf.txt').read_text()
                self.assertIn(f'mat_queue_mode {queue}\nmap c5m1_waterfront coop', replay)
                self.assertIn('Test_Wait 24', replay)
                self.assertIn('setpos_exact -512.03 352.90 -371.35', replay)
                self.assertIn('setang_exact 4.28 -129.27 0', replay)
                self.assertEqual(replay.count('impulse 100'), 2)
                self.assertEqual(replay.count('script PerfLoad()'), 4)
                self.assertNotIn('+forward', replay)

    @unittest.skipUnless(shutil.which('pwsh'), 'PowerShell 7 required')
    def test_generated_route_uses_balanced_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            stage = Path(tmp)
            (stage/'left4dead2/testscripts').mkdir(parents=True)
            (stage/'bin').mkdir()
            (stage/'left4dead2.exe').touch()
            (stage/'bin/shaderapidx11.dll').touch()
            path = stage/'acceptance'
            subprocess.run(['pwsh','-NoProfile','-File',str(scripts/'measure-perf.ps1'),
                            '-Scene','horde','-Crowd','-Uncapped','-Seconds','12',
                            '-PrepareOnly','-OutputDir',str(path),'-Stage',str(stage)],
                           check=True,capture_output=True)
            replay = (path/'perf.txt').read_text()
            self.assertNotIn('perf_detail_phase',replay)
            self.assertEqual(replay.count('script PerfCrowdSample()'),6)
            self.assertLess(replay.index('PERF_BEGIN'),replay.index('script PerfCrowd()'))
            path = stage/'formal'
            subprocess.run(['pwsh','-NoProfile','-File',str(scripts/'measure-perf.ps1'),
                            '-Scene','horde','-Crowd','-Uncapped','-Seconds','8',
                            '-CrowdRoute','combat','-PrepareOnly','-OutputDir',str(path),
                            '-Stage',str(stage)], check=True,capture_output=True)
            replay = (path/'perf.txt').read_text()
            self.assertNotIn('perf_detail_phase', replay)
            self.assertEqual(replay.count('script PerfCrowd()'), 1)
            self.assertLess(replay.index('script PerfCrowd()'), replay.index('PERF_BEGIN'))
            self.assertLess(replay.index('director_force_panic_event'), replay.index('PERF_BEGIN'))
            lines = replay.split('PERF_BEGIN')[1].split('PERF_END')[0].splitlines()
            self.assertEqual(lines.count('script PerfRoutePoint()'), 8)
            self.assertEqual(lines.count('+attack'), 8)
            for key in ('attack', 'forward', 'back', 'moveleft', 'moveright'):
                self.assertEqual(lines.count('+'+key), lines.count('-'+key))
            self.assertAlmostEqual(sum(float(line.split()[1]) for line in lines
                                       if line.startswith('Test_Wait ')), 8)
            path = stage/'training'
            subprocess.run(['pwsh','-NoProfile','-File',str(scripts/'measure-perf.ps1'),
                            '-Scene','horde','-Crowd','-Uncapped','-Seconds','8',
                            '-CrowdRoute','combat','-PrepareOnly','-OutputDir',str(path),
                            '-Stage',str(stage),'-TrainingPack',str(stage)], check=True,capture_output=True)
            replay = (path/'perf.txt').read_text()
            self.assertIn('map tgxl_day coop', replay)
            self.assertIn('setpos_exact -2580 -870 1290', replay)
            self.assertNotIn('director_stop', replay)
            for route in ('fixed', 'moving', 'combat'):
                path = stage/route
                subprocess.run(['pwsh', '-NoProfile', '-File', str(scripts/'measure-perf.ps1'),
                                '-Scene', 'horde', '-ClientProbe', '-Crowd', '-Seconds', '9',
                                '-CrowdRoute', route, '-PrepareOnly', '-OutputDir', str(path),
                                '-Stage', str(stage), '-ExtraArgs', '-perfbones'],
                               check=True, capture_output=True)
                lines = (path/'perf.txt').read_text().splitlines()
                self.assertLess(lines.index('perf_bones_phase 1'), lines.index('perf_detail_phase 1'))
                self.assertGreater(lines.index('perf_bones_phase 0'), lines.index('perf_detail_phase 0'))
                self.assertEqual(lines.count('script PerfRoutePoint()'), 0 if route=='fixed' else 9)
                self.assertEqual(lines.count('+attack'), 9 if route=='combat' else 0)
                self.assertEqual(lines.count('noclip'), 1 if route=='fixed' else 2)
                for key in ('attack', 'forward', 'back', 'moveleft', 'moveright'):
                    self.assertEqual(lines.count('+'+key), lines.count('-'+key))
                section = lines[lines.index('perf_detail_phase 2'):lines.index('perf_detail_phase 0')]
                self.assertAlmostEqual(sum(float(line.split()[1]) for line in section
                                           if line.startswith('Test_Wait ')), 9)

    def test_only_dynamic_routes_allow_endpoint_variance(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path/'perf.txt').write_text('replay')
            def identity(mode, start, end):
                (path/'run.json').write_text(json.dumps(dict(Map='c1m2', Scene='horde', Command='run',
                                                             Seconds=20, Warmup=8, CrowdRoute=mode)))
                (path/'summary.json').write_text(json.dumps(dict(Poses=[start, end])))
                return probe['identity'](path)
            self.assertEqual(identity('moving',1,2), identity('moving',1,3))
            self.assertNotEqual(identity('fixed',1,2), identity('fixed',1,3))
            self.assertNotEqual(identity('moving',1,2), identity('combat',1,2))
            self.assertNotEqual(identity('moving',1,2), identity('moving',2,2))
