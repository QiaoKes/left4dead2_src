"""Approve an immutable local Render Lab snapshot, or compare against one."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import re

import numpy as np


LAYOUT = dict(width=64, height=64, frames=6, elements=24576)
TOLERANCE = 1e-5
# These are microbenchmarks in milliseconds per draw, not game frame budgets.
LIMITS = {'cpu_submit_ms': {'percent': 5, 'floor_ms': .0001},
          'gpu_ms': {'percent': 8, 'floor_ms': .0001}}


def _require(condition, reason):
    if not condition:
        raise ValueError(reason)


def _read(path):
    _require(path.is_file() and not path.is_symlink(), f'Missing or linked artifact: {path}')
    return path.read_bytes()


def _json(data):
    obj = json.loads(data)
    _require(isinstance(obj, dict), 'Expected a JSON object')
    return obj


def _digest(data):
    return hashlib.sha256(data).hexdigest()


def _evidence(root):
    blobs = {'manifest.json': _read(root / 'manifest.json')}
    manifest = _json(blobs['manifest.json'])
    backend = manifest.get('backend')
    _require(backend in ('warp', 'hardware') and all(manifest.get(k) == v for k, v in LAYOUT.items()),
             'Unexpected Render Lab backend or layout')
    identity = {'backend': backend}
    if backend == 'hardware':
        blobs['hardware.json'] = _read(root / 'hardware.json')
        hw = _json(blobs['hardware.json'])
        _require(hw.get('backend') == 'd3d11-hardware', 'Unexpected hardware backend')
        for key in ('adapter', 'driver_version', 'vendor_id', 'device_id'):
            value = hw.get(key)
            if key.endswith('_id'):
                _require(type(value) is int and value > 0, 'Missing device identity: ' + key)
            else:
                _require(isinstance(value, str) and value.strip(), 'Missing device identity: ' + key)
            identity[key] = value
    else:
        _require(not (root / 'hardware.json').exists(), 'Mixed WARP and hardware evidence')
    images = {}
    for path in [root / 'frames.bin', *sorted(root.glob('*.rgba'))]:
        _require(path.name == 'frames.bin' or re.fullmatch(r'[A-Za-z0-9_-]+\.rgba', path.name),
                 f'Invalid artifact name: {path.name}')
        data = _read(path)
        count = LAYOUT['elements'] if path.name == 'frames.bin' else LAYOUT['width'] * LAYOUT['height']
        _require(len(data) == count * 16, 'Truncated or oversized buffer: ' + path.name)
        array = np.frombuffer(data, dtype='<f4').reshape(count, 4)
        _require(np.isfinite(array).all(), 'Nonfinite buffer: ' + path.name)
        blobs[path.name] = data
        images[path.name] = array
    return identity, blobs, images


def _check_review(report_data, identity, blobs, images):
    report = _json(report_data)
    _require(report.get('passed') is True, 'Only passing runs can be approved')
    _require(report.get('backend', 'd3d11-' + identity['backend']) in
             (identity['backend'], 'd3d11-' + identity['backend']), 'Report backend mismatch')
    recorded = report.get('artifacts')
    _require(isinstance(recorded, dict), 'Missing reviewed artifact hashes')
    _require(set(images) == {k for k in recorded if k == 'frames.bin' or k.endswith('.rgba')},
             'Changed image inventory since evaluation')
    for name, data in blobs.items():
        if name != "results.json":
            _require(recorded.get(name) == _digest(data), 'Changed since evaluation: ' + name)


def approve(out: Path, golden: Path):
    """Write the index last so an interrupted approval cannot become valid."""
    report_data = _read(out / 'results.json')
    identity, blobs, images = _evidence(out)
    _check_review(report_data, identity, blobs, images)
    blobs['results.json'] = report_data
    index = dict(schema=1, identity=identity, absolute_tolerance=TOLERANCE, p95_limits=LIMITS,
                 sha256={name: _digest(data) for name, data in blobs.items()})
    golden.mkdir(parents=True, exist_ok=False)
    for name, data in blobs.items():
        with (golden / name).open('xb') as dest:
            dest.write(data)
    with (golden / 'golden.json').open('x', encoding='utf8') as dest:
        json.dump(index, dest, indent=2)
    return index


def _pair(out, golden):
    _require(out.resolve() != golden.resolve(), 'Baseline cannot be its own candidate')
    index = _json(_read(golden / 'golden.json'))
    _require(index.get('schema') == 1 and index.get('absolute_tolerance') == TOLERANCE
             and index.get('p95_limits') == LIMITS, 'Unexpected baseline schema or thresholds')
    device, reference, expected = _evidence(golden)
    reference['results.json'] = _read(golden / 'results.json')
    _require(index.get('sha256') == {k: _digest(v) for k, v in reference.items()},
             'Baseline digest mismatch')
    _check_review(reference['results.json'], device, reference, expected)
    current, candidate, actual = _evidence(out)
    _require(device == index.get('identity') == current, 'Backend, adapter or driver mismatch')
    _require(actual.keys() == expected.keys(), 'Candidate image inventory mismatch')
    return reference, expected, candidate, actual


def verify(out: Path, golden: Path):
    _, expected, _, actual = _pair(out, golden)
    results = []
    for name, ref in expected.items():
        error = np.abs(actual[name].astype(np.float64) - ref).max(axis=1)
        failed = int(np.count_nonzero(error > TOLERANCE))
        metrics = dict(max_error=float(error.max()), mae_peak_channel=float(error.mean()),
                       failed_pixels=failed, pixels=len(error), tolerance=TOLERANCE)
        results.append(dict(name='golden_' + name, passed=failed == 0, metrics=metrics))
    return results


def _timings(blobs):
    _require('hardware.json' in blobs, 'Performance comparison requires a hardware baseline')
    hw = _json(blobs['hardware.json'])
    setup = tuple(hw.get(k) for k in ('warmup', 'batches', 'repetitions'))
    _require(all(type(v) is int and v > 0 for v in setup), 'Invalid timing setup')
    rows = hw.get('workloads')
    _require(isinstance(rows, list) and rows, 'Missing workloads')
    timings = {}
    for row in rows:
        _require(isinstance(row, dict), 'Invalid workload')
        name = row.get('name')
        _require(isinstance(name, str) and re.fullmatch(r'[A-Za-z0-9_-]+', name) and name not in timings,
                 'Missing or duplicate workload name')
        timings[name] = {}
        lost = row.get('disjoint_batches')
        _require(type(lost) is int and lost >= 0, 'Invalid disjoint batch count')
        for key in LIMITS:
            data = row.get(key)
            _require(isinstance(data, dict), f'Missing {name} {key}')
            n, value = data.get('count'), data.get('p95')
            _require(type(n) is int and n >= .75*setup[1] and (n + lost) % setup[1] == 0
                     and n >= .75*(n + lost), 'Invalid sample count: ' + name)
            _require(type(value) in (int, float) and math.isfinite(value) and value > 0,
                     f'Invalid {name} {key} P95')
            timings[name][key] = value
    return setup, timings


def performance(out: Path, golden: Path, repeats=()):
    reference, _, candidate, _ = _pair(out, golden)
    setup, expected = _timings(reference)
    other, actual = _timings(candidate)
    _require(setup == other and expected.keys() == actual.keys(), 'Timing setup or workloads differ')
    runs = [actual]
    for path in repeats:
        _, _, extra, _ = _pair(path, golden)
        extra_setup, timings = _timings(extra)
        _require(setup == extra_setup and expected.keys() == timings.keys(), 'Repeat workload mismatch')
        runs.append(timings)
    results = []
    for name, values in expected.items():
        metrics = {}
        passed = True
        uncertain = False
        for key, base in values.items():
            samples = [run[name][key] for run in runs]
            value = float(np.median(samples))
            metrics[key + '_runs'] = len(samples)
            metrics[key + '_min_p95'] = min(samples)
            metrics[key + '_max_p95'] = max(samples)
            limits = LIMITS[key]
            ceiling = base + max(base * limits['percent'] / 100, limits['floor_ms'])
            metrics[key + '_baseline_p95'] = base
            metrics[key + '_p95'] = value
            metrics[key + '_limit'] = ceiling
            metrics[key + '_delta_pct'] = 100 * (value - base) / base
            if value > ceiling:
                passed = False
                if min(samples) <= ceiling:
                    uncertain = True
                else:
                    metrics['confirmed_excess'] = 1
        verdict = 'pass' if passed else ('inconclusive' if uncertain and 'confirmed_excess' not in metrics else 'regression')
        results.append(dict(name='perf_' + name, passed=passed, verdict=verdict, metrics=metrics))
    return results


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('golden', type=Path)
    parser.add_argument('--approve', action='store_true', required=True)
    args = parser.parse_args()
    try:
        approve(args.out, args.golden)
    except (ValueError, OSError) as error:
        parser.error(str(error))
    print(args.golden / 'golden.json')
