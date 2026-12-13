"""Audit paired DX11 clothing captures, with and without BC5 normals."""
import csv
import json
from pathlib import Path
import re
import sys

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1] / 'build/perf'
MODELS = ('coach', 'gambler', 'mechanic', 'producer')
LIGHTS = ('ambient', 'lit', 'return')


def read_capture(run, bc5, smaa=None):
    if not re.fullmatch('[0-9a-f]{10}', run):
        raise ValueError('Expected a survivor_motion run suffix')
    folder = ROOT / ('survivor_motion-vis_' + run)

    def read(name):
        return (folder / name).read_text(encoding='utf-8-sig', errors='replace')

    log = read('console.log')
    game = read('game.log')
    mode = 2 if smaa is None else smaa
    expected_aa = f'DX11_SMAA mode={mode} size=1280x720 passes={3 if mode else 0}'
    if (read('exit.txt').strip() != '0' or 'ShaderAPI: connected shaderapidx11.dll' not in game
            or f'DX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1 smaa={mode}' not in game
            or set(re.findall(r'^DX11_SMAA .+$', log, re.M)) != {expected_aa} or 'SURVIVOR_MOTION_END' not in log
            or re.search(r'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Unknown command: ', log, re.M)):
        raise ValueError('Incomplete DX11 clothing run')
    report = json.loads(read('survivors.json'))
    if len(set(report['drawn'])) != 4 or set(report['passes']) != {'0', '1'} or report.get('uploads', 0) != 4 * bc5:
        raise ValueError('Expected four clothing draws, base and projector passes, and matching normal uploads')
    hashes = {Path(row['Path']).name: row['Hash'] for row in csv.DictReader(read('hashes.csv').splitlines())}
    if len(hashes) != 6 or not all(re.fullmatch('[0-9A-Fa-f]{64}', h) for h in hashes.values()):
        raise ValueError('Incomplete build hashes')
    hashes['scenario'] = read('scenario.txt').replace(f'vis_{run}_', '')
    frames = []
    rows = iter(line for line in log.splitlines() if line.startswith(('CLOTH ', 'setpos ', "Wrote 'screenshots/")))

    def sample(cycle, name):
        for model in MODELS:
            expected = f'CLOTH models/survivors/survivor_{model}.mdl Heal_Self_Standing_06 {cycle:g}'
            if next(rows, '').strip() != expected:
                raise ValueError('Missing or mismatched pose ' + expected)
        pose = next(rows, '').replace(';setang', '').split()
        if len(pose) != 7 or not np.allclose(list(map(float, pose[1:])), [2300, 4890, 506, 6, -90, 0], atol=.01, rtol=0):
            raise ValueError('Clothing camera moved')
        if f"/vis_{run}_{name}'" not in next(rows, ''):
            raise ValueError('Missing capture ' + name)
        with Image.open(folder / name) as im:
            if im.size != (1280, 720) or im.mode != 'RGB':
                raise ValueError('Unexpected image format')
            gray = np.asarray(im.convert('L'), dtype=np.float32)
            return np.stack([gray[300:460, x-68:x+68] for x in (250, 505, 750, 1000)])

    for i in range(8):
        for light in LIGHTS:
            frames.append(sample(i/8, f'cloth_{light}_{i}.jpg'))
    frames = np.array(frames).reshape(8, 3, 4, 160, 136).swapaxes(0, 1)
    if smaa is not None:
        args = read('args.txt')
        if args.count('-dx11smaa ') != 1 or f'-dx11smaa {mode} ' not in args or 'mat_force_tonemap_scale 1' not in hashes['scenario'].splitlines():
            raise ValueError('Wrong SMAA override or exposure')
        hashes['args'] = args.replace('vis_' + run, 'ID').replace(f'-dx11smaa {mode}', 'AA')
        cycles = list(range(8, 25)) + list(range(23, 7, -1))
        arc = np.stack([sample(c/64, f'cloth_arc_{i:02}.jpg') for i, c in enumerate(cycles)])
    if next(rows, None) is not None:
        raise ValueError('Unexpected extra sample')
    return (frames, hashes) if smaa is None else (frames, hashes, arc)


def mad(delta):
    return np.abs(delta).mean(axis=(-1, -2))


def metrics(frames):
    ambient, lit, restored = frames
    motion = mad(np.diff(ambient, axis=0))
    gain = (lit - ambient).mean(axis=(-1, -2))
    residual = mad(restored - ambient)
    # Units are 8-bit luma levels averaged over each torso. A script can
    # report valid cycles even when the client is showing a frozen pose.
    for label, failed in [('frozen pose', motion < .5), ('missing light', gain < .5),
                          ('light-off mismatch', residual > 1.5)]:
        if failed.any():
            i, model = np.argwhere(failed)[0]
            raise ValueError(f'{label}: {MODELS[model]} at sample {i}')
    return dict(minMotion=motion.min(0), minGain=gain.min(0), maxResidual=residual.max(0))


def compare(normal, control):
    result = {}
    for label, frames in [('bc5', normal), ('control', control)]:
        result[label] = {k: v.tolist() for k, v in metrics(frames).items()}
    difference = mad(normal[1] - control[1]).mean(0)
    if (difference == 0).any():
        raise ValueError('Identical lit clothing samples')
    result['models'] = MODELS
    result['litDifference'] = difference.tolist()
    return result


def arc_metrics(arc):
    if arc.shape[:2] != (33, 4) or not np.isfinite(arc).all():
        raise ValueError('Incomplete clothing arc')
    step = mad(np.diff(arc, axis=0))
    reverse = mad(arc[:16] - arc[:16:-1])
    if step.min() < .5:
        raise ValueError('Frozen clothing arc')
    if reverse.max() > 1.5:
        raise ValueError('Unmatched reverse pose')
    # Report temporal changes separately. They include real movement and
    # cannot be interpreted as a direct measurement of shimmer.
    axes = (0, 2, 3)
    return dict(minStep=step.min(0), maxReturn=reverse.max(0),
                horizontal=np.abs(np.diff(arc, n=2, axis=-1)).mean(axes),
                vertical=np.abs(np.diff(arc, n=2, axis=-2)).mean(axes),
                temporal=np.abs(np.diff(arc, n=2, axis=0)).mean(axes),
                mean=arc.mean(axes), p99=np.percentile(arc, 99, axis=axes))


def compare_smaa(runs):
    if len(runs) != 3 or len(set(runs)) != 3:
        raise ValueError('Pass three distinct Off, High and Ultra runs')
    results = []
    for mode, run in enumerate(runs):
        frames, signature, arc = read_capture(run, True, mode)
        stats = {**metrics(frames), **arc_metrics(arc)}
        if mode == 0:
            reference, baseline = signature, stats
        elif signature != reference:
            raise ValueError('Mismatched modules, settings or script')
        elif np.any(np.abs(stats['mean'] - baseline['mean']) > 1):
            raise ValueError('Unmatched illumination across modes')
        results.append(dict(mode=mode, run=run, **{key: np.round(value.astype(float), 4).tolist()
                                                   for key, value in stats.items()}))
    return dict(models=MODELS, runs=results)


if __name__ == '__main__':
    if sys.argv[1:2] == ['--smaa']:
        print(json.dumps(compare_smaa(sys.argv[2:]), indent=2))
    else:
        normal, a = read_capture(sys.argv[1], True)
        control, b = read_capture(sys.argv[2], False)
        if a != b:
            raise ValueError('Mismatched builds')
        print(json.dumps(compare(normal, control)))
