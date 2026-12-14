"""Validate DX11 offscreen captures on WARP or the hardware adapter."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import time
import zlib

ROOT = Path(__file__).resolve().parents[1]
LAB = ROOT / 'tests/renderlab'
N = 64
NAMES = ['world_probe', 'model_phong', 'gtao_arc', 'ssgi_history', 'ssr_delta', 'world_transition']


def reference(name, x, y):
    """Closed-form answers for the fixed gradients, independent of shader code."""
    u, v = (x + .5) / N, (y + .5) / N
    tint = (u, v, u*v)
    if name == 'world_probe':
        return (*tint, v) if x >= 32 else (0, 0, 0, 1)
    if name == 'world_transition':
        t = min(1, max(0, 2*v - .5)) if x < 32 else .5
        weight = t*t*(3 - 2*t)
        return weight, u*(1 - weight), u, 1
    if name == 'model_phong':
        a = .04*u*v if x >= 32 else 0
        return (a, a/2, a/4, 1)
    if name == 'gtao_arc':
        return (math.sin(u*math.pi/2)**2,)*3 + (1,)
    if name == 'ssgi_history':
        # No history after switch-off. Otherwise 65% reuse of 80% intensity.
        return tuple(.87*c if x >= 32 else 0 for c in tint) + (1,)
    if name == 'ssr_delta':
        hit = x >= 32 and v < .65
        return tuple(.75*c if hit else 0 for c in tint) + (int(hit),)
    raise ValueError(name)


def load_cases(path):
    spec = json.loads(path.read_text(encoding='utf8'))
    cases = spec['cases']
    if spec['schema'] != 1 or spec['size'] != [N, N] or [c['name'] for c in cases] != NAMES:
        raise ValueError('Layout differs from lab.hlsl')
    for case in cases:
        tol = case['tolerance']
        if not 0 < tol <= .001:
            raise ValueError('Invalid linear tolerance')
        covered = set()
        for box in case['regions'].values():
            x, y, r, b = box
            if not (0 <= x < r <= N and 0 <= y < b <= N):
                raise ValueError('Invalid region')
            covered.update(j*N+i for j in range(y, b) for i in range(x, r))
        if len(covered) != N*N:
            raise ValueError('Incomplete regions')
    return cases


def png(path, pixels, gain):
    # Linear RGB preview only. Acceptance uses raw float4, including alpha.
    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag+data))
    raw = bytearray()
    for i, p in enumerate(pixels):
        if i % N == 0:
            raw.append(0)
        raw.extend(round(255*min(1, max(0, c*gain))) for c in p[:3])
    header = struct.pack('>IIBBBBB', N, N, 8, 2, 0, 0, 0)
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header)
                     + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def compare(case, actual, out):
    name = case['name']
    expected = [reference(name, i % N, i // N) for i in range(N*N)]
    errors = [max(abs(a-b) for a, b in zip(p, q)) for p, q in zip(actual, expected)]
    regions = {}
    tol = case['tolerance']
    for key, (x, y, r, b) in case['regions'].items():
        values = sorted(errors[j*N+i] for j in range(y, b) for i in range(x, r))
        regions[key] = dict(mean=sum(values)/len(values), maximum=values[-1],
                            p95=values[math.ceil(.95*len(values))-1],
                            failed_pixels=sum(e > tol for e in values))
    gain = 25 if name == 'model_phong' else 1
    png(out / (name+'-expected.png'), expected, gain)
    png(out / (name+'-actual.png'), actual, gain)
    png(out / (name+'-diff.png'), [(e, 0, 0) for e in errors], 1/tol)
    return dict(name=name, regions=regions, passed=max(errors) <= tol, tolerance=tol, preview_gain=gain)


def evaluate(data, cases, out):
    if len(data) != len(NAMES)*N*N*16:
        raise ValueError('Invalid WARP buffer length')
    pixels = list(struct.iter_unpack('<4f', data))
    if any(not math.isfinite(c) for p in pixels for c in p):
        raise ValueError('Non-finite WARP output')
    return [compare(case, pixels[i*N*N:(i+1)*N*N], out) for i, case in enumerate(cases)]


def digest(data):
    return hashlib.sha256(data).hexdigest()


def run(args, out):
    import lab_effects
    import lab_golden
    import lab_passes
    import lab_report

    cases = load_cases(args.manifest)
    start = time.perf_counter()
    backend = 'hardware' if args.hardware else 'warp'
    exe = args.exe.resolve()
    command = [exe, out] + (['--hardware'] if args.hardware else [])
    sources = [exe, args.manifest.resolve(), *LAB.glob('*.hlsl'), *LAB.glob('*.cpp'),
               *LAB.glob('*.h'), Path(__file__), *Path(__file__).parent.glob('lab_*.py')]
    shaders = ROOT/'src/materialsystem/shaderapidx11'
    sources.extend(shaders.rglob('*.hlsl*'))
    sources.extend((shaders/'thirdparty/smaa').glob('*.h'))

    def inputs():
        return {str(p.relative_to(ROOT) if p.is_relative_to(ROOT) else p): digest(p.read_bytes())
                for p in sorted(sources) if p.is_file()}

    hashes = inputs()
    subprocess.run(command, check=True, timeout=120)
    if hashes != inputs():
        raise ValueError('Source or executable changed during capture')
    manifest = json.loads((out/'manifest.json').read_text())
    if manifest != dict(backend=backend, width=N, height=N, frames=len(NAMES), elements=N*N*len(NAMES)):
        raise ValueError('Unexpected backend or buffer layout')
    results = evaluate((out/'frames.bin').read_bytes(), cases, out)
    results.extend(lab_effects.evaluate(out, flip=args.flip))
    results.extend(lab_passes.evaluate(out))
    if args.golden:
        results.extend(lab_golden.verify(out, args.golden))
    if args.perf_gate:
        repeats = []
        for number in (2, 3):
            other = out/f'repeat-{number}'
            subprocess.run([exe, other, '--hardware'], check=True, timeout=120)
            if hashes != inputs():
                raise ValueError('Sources changed during hardware repeats')
            checks = lab_golden.verify(other, args.golden)
            results.extend(dict(c, name=f"repeat{number}_"+c['name']) for c in checks if not c['passed'])
            repeats.append(other)
        results.extend(lab_golden.performance(out, args.golden, repeats))

    artifacts = [out/'frames.bin', out/'manifest.json', *sorted(out.glob('*.rgba'))]
    hardware = None
    if args.hardware:
        artifacts.append(out/'hardware.json')
        hardware = json.loads(artifacts[-1].read_text(encoding='utf8'))
        if hardware['backend'] != 'd3d11-hardware' or not hardware['workloads']:
            raise ValueError('Missing hardware measurements')
        expected = {'lab_cs', 'gtao', 'ssgi', 'ssr', 'composite', 'shadow', 'point', 'point_move',
                    'point_off', 'brdf', 'particle', 'refraction', 'bloom_base', 'bloom', 'bloom_x',
                    'bloom_xy', 'smaa_edges', 'smaa_weights', 'smaa',
                    'meter', 'adapt', 'tonemap', 'viewport', 'fog'}
        if {row['name'] for row in hardware['workloads']} != expected:
            raise ValueError('Incomplete hardware workload coverage')
    passed = all(case['passed'] for case in results)
    report = dict(schema=2, backend='d3d11-'+backend, cases=results, passed=passed,
                  hardware=hardware, flip=args.flip, sha256=hashes,
                  golden=str(args.golden.resolve()) if args.golden else None,
                  artifacts={p.name: digest(p.read_bytes()) for p in artifacts})
    lab_report.previews(out)
    report['seconds'] = time.perf_counter()-start
    lab_report.write(out, report)
    print(f"{sum(c['passed'] for c in results)}/{len(results)} passed in {report['seconds']:.3f}s, {out}")
    for case in results:
        if not case['passed']:
            print('REVIEW' if case.get('verdict') == 'inconclusive' else 'FAIL', case['name'], case.get('metrics', case.get('regions')))
    failures = [c for c in results if not c['passed']]
    if failures and all(c.get('verdict') == 'inconclusive' for c in failures):
        return 3
    return 0 if passed else 2


def main():
    import sys
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--manifest', type=Path, default=LAB/'cases.json')
    parser.add_argument('--exe', type=Path, default=ROOT/'build/windows/x64/release/renderlab_warp.exe')
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--hardware', action='store_true')
    parser.add_argument('--flip', action='store_true')
    parser.add_argument('--golden', type=Path)
    parser.add_argument('--perf-gate', action='store_true')
    parser.add_argument('--capture-on-failure', action='store_true')
    args = parser.parse_args()
    if args.perf_gate and not (args.hardware and args.golden):
        parser.error('--perf-gate requires --hardware and --golden')
    if args.flip:
        sys.path.append(str(ROOT/'build/tools/renderlab'))
    out = args.out.resolve()
    if out.exists():
        parser.error('use a fresh output directory')
    out.mkdir(parents=True, exist_ok=False)
    try:
        status = run(args, out)
    except (OSError, ValueError, RuntimeError, ImportError, KeyError, subprocess.SubprocessError) as error:
        (out/'error.json').write_text(json.dumps(dict(passed=False,error=str(error))),encoding='utf8')
        print(f'Invalid run: {error}', file=sys.stderr)
        status = 1
    if status == 2 and args.capture_on_failure:
        # Re-run outside the timing window. A diagnostic capture can never turn a failure green.
        try:
            capture = out/'diagnostic'
            subprocess.run([args.exe.resolve(), capture, '--capture'], check=True, timeout=120)
            files = list(capture.glob('*.rdc'))
            if len(files) != 1 or not files[0].stat().st_size:
                raise ValueError('Expected one RenderDoc capture')
            print('Diagnostic hardware replay:', files[0])
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            print('Capture unavailable:', error, file=sys.stderr)
    return status


if __name__ == '__main__':
    raise SystemExit(main())
