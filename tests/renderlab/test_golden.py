import hashlib
import json
from pathlib import Path
import struct
import tempfile
import unittest

from scripts.lab_golden import approve, performance, verify


class GoldenTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.out = Path(temp.name) / 'out'
        self.out.mkdir()
        self.golden = Path(temp.name) / 'golden'
        self.manifest = dict(backend='warp', width=64, height=64, frames=6, elements=24576)
        self.write('manifest.json', self.manifest)
        (self.out / 'frames.bin').write_bytes(bytes(16 * self.manifest['elements']))
        (self.out / 'ao.rgba').write_bytes(bytes(65536))
        self.record()

    def write(self, name, data):
        (self.out / name).write_text(json.dumps(data), encoding='utf8')

    def record(self, passed=True):
        artifacts = {file.name: hashlib.sha256(file.read_bytes()).hexdigest()
                     for file in self.out.iterdir() if file.name != 'results.json'}
        self.write('results.json', dict(passed=passed, artifacts=artifacts))

    def hardware(self):
        self.write('manifest.json', dict(self.manifest, backend='hardware'))
        hw = dict(backend='d3d11-hardware', adapter='GPU', driver_version='1.2.3.4',
                  vendor_id=1, device_id=2, warmup=128, batches=24, repetitions=32,
                  workloads=[dict(name='ao', disjoint_batches=0, cpu_submit_ms=dict(count=24, p95=.00001),
                                  gpu_ms=dict(count=24, p95=.01))])
        self.write('hardware.json', hw)
        self.record()
        approve(self.out, self.golden)
        return hw

    def test_requires_success_matching_digests_and_fresh_directory(self):
        self.record(False)
        with self.assertRaises(ValueError):
            approve(self.out, self.golden)
        self.record()
        (self.out / 'ao.rgba').write_bytes(struct.pack('<f', .5) + bytes(65532))
        with self.assertRaisesRegex(ValueError, 'since evaluation'):
            approve(self.out, self.golden)
        self.record()
        approve(self.out, self.golden)
        with self.assertRaises(FileExistsError):
            approve(self.out, self.golden)
        with self.assertRaisesRegex(ValueError, 'hardware'):
            performance(self.out, self.golden)

    def test_detects_alpha_drift_but_tolerates_float_noise(self):
        approve(self.out, self.golden)
        for value, passed in ((.000001, True), (.01, False)):
            (self.out / 'ao.rgba').write_bytes(bytes(65532) + struct.pack('<f', value))
            result = verify(self.out, self.golden)
            self.assertTrue(result[0]['passed'])
            self.assertEqual(result[1]['name'], 'golden_ao.rgba')
            self.assertEqual(result[1]['passed'], passed)
            self.assertEqual(result[1]['metrics']['failed_pixels'], int(not passed))

    def test_rejects_tampering_missing_and_nonfinite_images(self):
        approve(self.out, self.golden)
        (self.out / 'ao.rgba').rename(self.out / 'other.rgba')
        with self.assertRaisesRegex(ValueError, 'inventory'):
            verify(self.out, self.golden)
        (self.out / 'other.rgba').rename(self.out / 'ao.rgba')
        for invalid in (b'', bytes(65532) + struct.pack('<f', float('nan'))):
            (self.out / 'ao.rgba').write_bytes(invalid)
            with self.assertRaises(ValueError):
                verify(self.out, self.golden)
        (self.out / 'ao.rgba').write_bytes(bytes(65536))
        (self.golden / 'ao.rgba').write_bytes(bytes(65532) + struct.pack('<f', 1e-9))
        with self.assertRaisesRegex(ValueError, 'digest'):
            verify(self.out, self.golden)

    def test_repeated_timing_requires_consistent_evidence(self):
        hw = self.hardware()
        from shutil import copytree
        good = self.out.parent / 'good'
        copytree(self.out, good)
        hw['workloads'][0]['gpu_ms']['p95'] = .02
        self.write('hardware.json', hw)
        slow = self.out.parent / 'slow'
        copytree(self.out, slow)
        self.assertEqual(performance(self.out, self.golden, [good, slow])[0]['verdict'], 'inconclusive')
        self.assertEqual(performance(self.out, self.golden, [slow])[0]['verdict'], 'regression')

    def test_performance_is_separate_and_has_noise_floor(self):
        hw = self.hardware()
        row = hw['workloads'][0]
        row['cpu_submit_ms']['p95'] = .00003
        row['gpu_ms']['p95'] = .0107
        self.write('hardware.json', hw)
        self.assertTrue(performance(self.out, self.golden)[0]['passed'])
        row['gpu_ms']['p95'] = .0109
        self.write('hardware.json', hw)
        self.assertFalse(performance(self.out, self.golden)[0]['passed'])
        self.assertTrue(all(item['passed'] for item in verify(self.out, self.golden)))

    def test_rejects_different_device_protocol_and_missing_workloads(self):
        hw = self.hardware()
        for change in (dict(adapter='another'), dict(driver_version=None), dict(batches=12),
                       dict(workloads=[]), dict(workloads=hw['workloads']*2)):
            self.write('hardware.json', dict(hw, **change))
            with self.assertRaises(ValueError):
                performance(self.out, self.golden)
        self.write('manifest.json', self.manifest)
        with self.assertRaises(ValueError):
            verify(self.out, self.golden)
