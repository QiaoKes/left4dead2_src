"""Exercise the foreground PresentMon regression gate without running the game."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[2] / 'scripts' / 'measure-perf.ps1'


def capture(folder, ms=10, run_changes=None, summary_changes=None):
    folder.mkdir(exist_ok=True)
    frames = int(7999 / ms)
    fps = round(1000 / ms, 3)
    period = int(ms * 10000)
    (folder / 'main-chain.csv').write_text(
        'ProcessID,SwapChainAddress,msBetweenPresents,QPCTime,PresentMode,SyncInterval,Dropped\n'
        + ''.join(f'1,0x1,{ms},{1 + i*period},Flip,0,0\n' for i in range(frames+1)))
    (folder / 'perf.txt').write_text(f'echo {folder.name}_PERF_BEGIN\n')
    (folder / 'perf_load.nut').write_text('// fixture')
    common = dict(Valid=True, VProf=False, BackgroundDiagnostic=False,
                  ClientProbe=False, CrowdRoute='combat', ProcessId=1)
    run = dict(**common, Trace=False, GameExit=0, PresentMonExit=0, LostEvents=0,
               HasCsv=True, Crowd=True, Scene='horde', Map='c1m2_streets', Machine='pc',
               Video='cfg', ContentHash='assets', Tool='1.0', Seconds=8, Warmup=8,
               Command=f'-testscript perf_{folder.name}.txt -perfuncapped',
               Markers=dict(BEGIN=1, END=80000001), Frequency=10000000)
    summary = dict(**common, BackgroundEnabled=0, CameraAligned=True, FocusPolls=50,
                   EngineFocusSamples=10, LostFocusPolls=0, EngineFocusLosses=0,
                   Created=150, HundredAlive=True, HordeAlive=dict(Minimum=150, Maximum=160),
                   CrowdFront=[144, 145, 143, 140], Route=dict(Points=9, DistanceXY=700, Shots=8),
                   ThreadModes=['2'], SwapChain='swap chain 2560x1440, vsync 0', Uncapped=True,
                   AverageFps=fps, Low1Fps=fps, Low01Fps=fps, P50ms=ms, P95ms=ms,
                   P99ms=ms, P999ms=ms, MaxMs=ms, Over16PerMinute=0, Over33PerMinute=0,
                   Samples=frames, FirstQpc=1, LastQpc=1 + frames*period, Dropped=0)
    (folder / 'run.json').write_text(json.dumps(run | (run_changes or {})))
    (folder / 'summary.json').write_text(json.dumps(summary | (summary_changes or {})))


@unittest.skipUnless(shutil.which('pwsh'), 'PowerShell 7 required')
class CompareTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base, self.candidate, self.output = (Path(tmp.name) / d for d in ('abc', 'def', 'out'))
        capture(self.base)

    def compare(self, code):
        proc = subprocess.run(['pwsh', '-NoProfile', '-File', SCRIPT, '-Baseline', self.base,
                               '-Candidate', self.candidate, '-OutputDir', self.output],
                              capture_output=True, encoding='utf-8', errors='replace', timeout=30)
        self.assertEqual(proc.returncode, code, proc.stderr + proc.stdout)
        return proc.stderr

    def test_present_only_requires_explicit_opt_in_and_omits_display_results(self):
        csv = self.base / 'present.csv'
        csv.write_text('ProcessID,SwapChainAddress,msBetweenPresents,QPCTime,SyncInterval\n'
                       '1,0x1,10,1,0\n1,0x1,10,100001,0\n')
        cmd = ['pwsh', '-NoProfile', '-File', SCRIPT, '-Summarize', csv,
               '-ProcessId', '1', '-OutputDir', self.output]
        self.assertNotEqual(subprocess.run(cmd, capture_output=True, timeout=15).returncode, 0)
        subprocess.run(cmd + ['-PresentOnly'], capture_output=True, timeout=15, check=True)
        result = json.loads((self.output / 'summary.json').read_text(encoding='utf-8-sig'))
        self.assertTrue(result['PresentOnly'])
        self.assertIsNone(result['Dropped'])
        self.assertEqual(result['Modes'], [])
        self.assertEqual(result['AverageFps'], 100)

    def test_limit_and_failure_reports(self):
        for ms, code, status in [(10.5, 0, 'pass'), (11, 2, 'fail')]:
            with self.subTest(ms=ms):
                capture(self.candidate, ms)
                self.compare(code)
                report = json.loads((self.output / 'comparison.json').read_text())
                self.assertEqual(report['Passed'], code == 0)
                statuses = {row['Metric']: row['Status'] for row in report['Metrics']}
                for key in ('AverageFps', 'Low1Fps', 'P95ms', 'P99ms'):
                    self.assertEqual(statuses[key], status)
                self.assertEqual(statuses['MaxMs'], 'info')
                self.assertTrue((self.output / 'comparison.csv').is_file())

    def test_invalid_evidence(self):
        cases = [
            (dict(Trace=True), {}, 'diagnostic'),
            ({}, dict(LostFocusPolls=1), 'diagnostic'),
            ({}, dict(Route=dict(Points=9, DistanceXY=0, Shots=8)), 'workload'),
            ({}, dict(Route=dict(Points=9, DistanceXY=700, Shots=0)), 'workload'),
            ({}, dict(HordeAlive=dict(Minimum=99, Maximum=150)), 'workload'),
            ({}, dict(Created=144), 'workload'),
            ({}, dict(P95ms=1), 'Inconsistent P95ms'),
            (dict(Video='other'), {}, 'Mismatch in Video'),
            (dict(Machine='other'), {}, 'Mismatch in Machine'),
            (dict(CrowdRoute='fixed'), dict(CrowdRoute='fixed'), 'Mismatch in CrowdRoute'),
        ]
        # Run all invalid inputs in a single host to avoid repeated PowerShell startup.
        for i, (run, summary, _) in enumerate(cases):
            capture(self.base.parent / f'def{i}', run_changes=run, summary_changes=summary)
        cmd = """
            Get-ChildItem -Directory def* | Sort-Object Name | ForEach-Object {
                try {
                    & $env:PERF_SCRIPT -Baseline abc -Candidate $_.Name -OutputDir out | Out-Null
                    'unexpected success'
                } catch { $_.Exception.Message }
            }
        """
        proc = subprocess.run(['pwsh', '-NoProfile', '-Command', cmd], cwd=self.base.parent,
                              env=dict(os.environ, PERF_SCRIPT=str(SCRIPT)),
                              capture_output=True, encoding='utf-8', errors='replace', timeout=30)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        for (_, _, error), message in zip(cases, proc.stdout.splitlines(), strict=True):
            self.assertIn(error, message)
        self.assertFalse((self.output / 'comparison.json').exists())
