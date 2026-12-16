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
