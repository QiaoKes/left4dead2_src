"""Read back a stock / soft-v1 courtyard pair. Metrics are diagnostics, not a flicker verdict."""
import argparse
import json
from pathlib import Path
import re
import runpy

import numpy as np
from PIL import Image

turn = runpy.run_path(str(Path(__file__).with_name('measure-courtyard-turn.py')))
suite = turn['suite']
FIXED = {'ordinary': (526, 37, (480, 370, 1040, 578)), 'close': (464, 78, (360, 230, 1040, 558))}
SWEEP = ['origin'] + [f'sweep_{i:02}' for i in range(32)]
SOFT = 'b4f6bf9005cf6bccb8bd9f416fb2a7d0fe3f33a263f225b78c5a271922d982c7.dds'


def walk_speed(log, scenario):
    if (re.findall(r'^noclip (ON|OFF)\s*$', log, re.M) != ['ON', 'OFF'] or
            re.findall(r'^(?:noclip|[+-](?:speed|moveright))$', scenario, re.M) !=
            ['noclip', 'noclip', '+speed', '+moveright', '-speed', '-moveright'] or
            'sv_noclipspeed' in scenario or 'noclip OFF' not in log.split('SWEEP_START')[0]):
        raise ValueError('Expected ground collision and walking input')
    values = re.findall(r'^WALK_VEL \(vector : \(([^)]+)\)\)', log, re.M)
    velocity = np.array([list(map(float, s.split(','))) for s in values])
    if velocity.shape != (48, 3) or not np.isfinite(velocity).all() or np.abs(velocity[:, 2]).max() > .1:
        raise ValueError('Invalid ground velocity samples')
    speed = np.linalg.norm(velocity[:, :2], axis=1)
    # Survivor walk cap in game/shared/terror/terrorshared.h. Allow acceleration.
    steady = np.abs(speed - 85) < .5
    if not steady[-16:].all() or speed.max() > 85.5 or (velocity[steady, :2] <= 0).any():
        raise ValueError('Missing sustained survivor walking speed')
    return dict(atSpeed=int(steady.sum()), peak=round(float(speed.max()), 3))


def trajectory(poses, metrics, walk=False):
    coords = np.asarray(poses, dtype=float)
    count = 49 if walk else 33
    if (coords.shape != (count, 6) or not np.isfinite(coords).all() or
            (not walk and not np.allclose(coords[:, 2:], [500, 19, 115, 0], rtol=0, atol=.01)) or
            (walk and (np.max(np.abs(coords[:, 2] - 510)) > 1.0 or
                       not np.allclose(coords[:, 3:], [19, 115, 0], rtol=0, atol=.01)))):
        raise ValueError('Invalid sweep camera')
    x, y = coords[:, 0], coords[:, 1]
    if (abs(x[0]-2260) > .01 or np.any(np.diff(x) < 0) or x[-1] < 2308 or
            np.max(np.abs(y-4760-(x-2260)*np.tan(np.radians(25)))) > .1):
        raise ValueError('Missing or off-axis sweep')
    # Collapse repeated positions before interpolating scalar metrics, never images.
    positions, ids = np.unique(x, return_inverse=True)
    gap = float(np.diff(positions)[positions[:-1] < 2308].max())
    if gap > 12:
        raise ValueError('Sparse sweep across common segment')
    values = np.asarray(metrics)
    if values.shape != (count, 4) or not np.isfinite(values).all() or np.any(values[:, [0, 2, 3]] <= 0):
        raise ValueError('Empty or invalid floor sample')
    grid = np.arange(2260, 2309, 4)
    sampled = np.array([np.interp(grid, positions, np.bincount(ids, col)/np.bincount(ids))
                        for col in values.T])
    return dict(maxGapX=round(gap, 3), distinctX=len(positions), sampleX=grid.tolist(),
                mean=sampled[0].round(3).tolist(), delta1=sampled[2].round(3).tolist(),
                delta4=sampled[3].round(3).tolist(),
                maxStepMean=round(float(np.abs(np.diff(sampled[0])).max()), 3))


def track_floor(previous, current, margin=48):
    """Estimate horizontal motion per eight-row strip on the flat floor."""
    # Use a common interior and fit one translation per strip. The offsets
    # change with perspective. Fit after subtracting the strip mean so gradual
    # exposure changes are reported separately from texture disagreement.
    def strips(image):
        return np.asarray(image, dtype=np.float32).reshape(-1, 8, image.shape[1])

    ref = strips(previous)[:, :, margin:-margin]
    ref = ref - ref.mean((1, 2), keepdims=True)
    cur = strips(current)
    offsets = np.arange(-margin, margin + 1)
    candidates = np.stack([cur[:, :, margin+d:margin+d+ref.shape[2]] for d in offsets])
    candidates -= candidates.mean((2, 3), keepdims=True)
    errors = np.mean((candidates - ref)**2, axis=(2, 3))
    best = errors.argmin(0)
    if np.any((best == 0) | (best == len(offsets)-1)):
        raise ValueError('Floor shift outside search window')
    idx = np.arange(len(best))
    nearest = candidates[best, idx]
    residual = ref - nearest
    # Blend only the two neighbouring pixel values at the measured position.
    fits = []
    for direction in (-1, 1):
        slope = candidates[best + direction, idx] - nearest
        weight = (residual*slope).sum((1, 2)) / np.maximum((slope*slope).sum((1, 2)), 1e-6)
        fits.append(np.abs(residual - np.clip(weight, 0, 1)[:, None, None]*slope).mean((1, 2)))
    return np.minimum(*fits), offsets[best]


def compensate_eye_height(padded, before, after):
    """Resample only Y for the fixed 19-degree view over the courtyard plane."""
    # Default 90-degree horizontal FOV at 4:3 gives f=480 at 720p. For a ray
    # (v down from centre), depth to Z=448 is height / (sin(p) + v*cos(p)).
    # A sideways step has zero forward component. Raising the eye by dz adds
    # dz*sin(p) to depth and dz*cos(p) to camera-space Y. No image fitting.
    sine, cosine = np.sin(np.radians(19)), np.cos(np.radians(19))
    v = (np.arange(440, 600) + .5 - 360) / 480
    depth = (before - 448) / (sine + v*cosine)
    dz = after - before
    shift = 480 * dz * (cosine - v*sine) / (depth + dz*sine)
    if padded.shape != (168, 416) or not np.isfinite(shift).all() or np.abs(shift).max() >= 4:
        raise ValueError('Floor projection outside vertical padding')
    rows = np.arange(4, 164) + shift
    lo = np.floor(rows).astype(int)
    weight = (rows-lo)[:, None].astype(np.float32)
    return padded[lo]*(1-weight) + padded[lo+1]*weight, float(np.abs(shift).max())


def tracking_stats(residuals, shifts, gradients):
    return dict(pairs=len(residuals), medianShift=float(np.median(shifts)),
                medianError=float(np.median(residuals)), meanAbsGradient=float(np.mean(gradients)),
                relativeError=float(np.mean(residuals)/np.mean(gradients)),
                p95Error=float(np.percentile(residuals, 95)),
                maxPairError=float(np.mean(residuals, axis=1).max()))


def exposure(log, scenario):
    if (re.findall(r'^mat_force_tonemap_scale .*$', scenario, re.M) != ['mat_force_tonemap_scale 0'] or
            re.search(r'^(?:mat_picmip|mat_mipmaptextures|mat_showmiplevels)\b', scenario, re.M) or
            re.findall(r'^[+-]moveright$', scenario, re.M) != ['+moveright', '-moveright']):
        raise ValueError('Expected automatic exposure, default mip and a continuous sweep')
    if re.findall(r'^(COURTYARD_MOTION_AUTO|SWEEP_START|COURTYARD_MOTION_END)\s*$', log, re.M) != [
            'COURTYARD_MOTION_AUTO', 'SWEEP_START', 'COURTYARD_MOTION_END']:
        raise ValueError('Missing or reordered motion markers')
    active = log.split('COURTYARD_MOTION_AUTO', 1)[1].split('COURTYARD_MOTION_END', 1)[0]
    samples = [float(v) for v in re.findall(r'^DX11: post histogram=1 clientScale=\S+ appliedScale=([\d.]+) ', active, re.M)]
    if not samples or min(samples) <= 0 or not np.isfinite(samples).all():
        raise ValueError('Missing active histogram samples')
    return samples


def inspect(run, expected):
    if not re.fullmatch('[a-f0-9]{10}', run):
        raise ValueError('Invalid run ID')
    path = Path(__file__).resolve().parents[1] / 'build/perf' / ('courtyard_motion-vis_'+run)
    walking = '+speed' in (path/'scenario.txt').read_text().splitlines()
    names = list(FIXED) + SWEEP + ([f'sweep_{i:02}' for i in range(32, 48)] if walking else [])
    folder, variant, log, poses, signature, dds = suite['capture'](run, 'motion', names)
    game = (folder/'game.log').read_text(errors='replace')
    zip_hash = (folder/'runtime.zip.sha256').read_text().strip().lower()
    if (variant != expected or not re.fullmatch('[a-f0-9]{64}', zip_hash) or
            'DX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1 smaa=2' not in game or
            'DX11_SMAA mode=2 size=1280x720 passes=3' not in log):
        raise ValueError('Unexpected variant, runtime or SMAA mode')
    if variant == 'soft' and (SOFT not in dds or not re.search(
            r'^PBR_PACK material=concrete/concrete_floor_02 root=.*[\\/]soft-v1[\\/]soft[\\/]local ', log, re.M)):
        raise ValueError('Expected soft-v1 albedo and pack path')
    report = dict(run=run, variant=variant, runtime=zip_hash, appliedScale=exposure(log, signature[1]))
    motion, samples, residuals, shifts, gradients = [], [], [], [], []
    corrected, corrected_shifts, vertical = [], [], []
    previous = None
    for name, (pos, angles) in zip(names, poses, strict=True):
        actual = list(map(float, (pos+' '+angles).split()))
        crop = (480, 440, 800, 600)
        if name in FIXED:
            z, pitch, crop = FIXED[name]
            if len(actual) != 6 or not np.allclose(actual, [2300, 4760, z, pitch, 115, 0], rtol=0, atol=.01):
                raise ValueError('Unsettled camera: '+name)
        with Image.open(folder/(name+'.jpg')) as image:
            if image.size != (1280, 720):
                raise ValueError('Unexpected resolution: '+name)
            if name not in FIXED:
                padded = np.asarray(image.crop((432, 436, 848, 604)).convert('L'))
                floor = padded[4:-4]
                if previous is not None and actual[0] <= 2308:
                    residual, shift = track_floor(previous, floor)
                    residuals.append(residual)
                    shifts.append(shift)
                    gradients.append(np.abs(np.diff(previous[:, 48:-48].astype(np.float32), axis=1)).mean())
                    if walking:
                        aligned, dy = compensate_eye_height(padded, motion[-1][2], actual[2])
                        error, dx = track_floor(previous, aligned)
                        corrected.append(error)
                        corrected_shifts.append(dx)
                        vertical.append(dy)
                previous = floor
            stats = turn['contrast'](np.asarray(image.crop(crop).convert('RGB')))
        if name in FIXED:
            if min(stats) <= 0:
                raise ValueError('Empty floor crop: '+name)
            report[name] = stats.round(4).tolist()
        else:
            motion.append(actual)
            samples.append(stats)
    report['motion'] = trajectory(motion, samples, walking)
    if walking:
        report['walk'] = walk_speed(log, signature[1])
        report['heightCompensated'] = tracking_stats(corrected, corrected_shifts, gradients)
        report['heightCompensated']['maxVerticalPixels'] = max(vertical)
    report['tracking'] = tracking_stats(residuals, shifts, gradients)
    return report, (zip_hash, signature)


def compare(stock, soft):
    first, a = inspect(stock, 'stock')
    second, b = inspect(soft, 'soft')
    if a != b:
        raise ValueError('Different runtime, modules or scenario')
    ratios = {k: (np.array(second[k])/first[k]).round(3).tolist() for k in FIXED}
    return dict(metrics=['mean', 'p90-p10', 'delta1', 'delta4'], stock=first, soft=second, ratio=ratios,
                review=['ordinary detail', 'near grain', 'obstruction and shimmer in motion'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stock')
    parser.add_argument('soft')
    args = parser.parse_args()
    print(json.dumps(compare(args.stock, args.soft), indent=2, allow_nan=False))
