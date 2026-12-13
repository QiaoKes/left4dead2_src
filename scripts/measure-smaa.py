"""Compare the three fixed street captures. Requires Pillow and NumPy."""
import csv
import json
from pathlib import Path
import re
import sys

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1] / 'build/perf'


def read_run(run, mode):
    if not re.fullmatch(r'[0-9a-f]{10}', run):
        raise ValueError('Expected a ten-digit capture ID')
    folder = ROOT / ('smaa_edges-vis_' + run)
    if (folder / 'exit.txt').read_text().strip() != '0':
        raise ValueError('Client failed')
    args = (folder / 'args.txt').read_text()
    if args.count('-dx11smaa ') != 1 or f'-dx11smaa {mode} ' not in args:
        raise ValueError('Wrong SMAA override')
    log = (folder / 'console.log').read_text(errors='replace')
    with (folder / 'hashes.csv').open(encoding='utf-8-sig') as f:
        hashes = [row['Hash'] for row in csv.DictReader(f)]
    if len(hashes) < 6 or 'SMAA_EDGES_END' not in log:
        raise ValueError('Incomplete capture')
    scenario = (folder / 'scenario.txt').read_text()
    signature = (hashes, args.replace('vis_' + run, 'ID').replace(f'-dx11smaa {mode}', 'AA'),
                 scenario.replace('vis_' + run, 'ID'))
    frames = []
    for name in ('hud', 'repeat', 'scene'):
        with Image.open(folder / f'smaa_edges_{name}.jpg') as im:
            w, h = im.size
            if (w, h) not in ((1280, 720), (2560, 1440)):
                raise ValueError('Unexpected dimensions')
            frames.append(np.asarray(im.convert('L'), dtype=np.float32))
    expected = f'DX11_SMAA mode={mode} size={w}x{h} passes={3 if mode else 0}'
    if set(re.findall(r'^DX11_SMAA .+$', log, re.M)) != {expected}:
        raise ValueError('Unexpected SMAA report')
    hud, repeat, scene = np.stack(frames)
    k = w // 1280
    # Sunlit sky and shaded road exclude overlays and moving survivor outlines.
    sky = scene[210*k:225*k, 720*k:748*k]
    road = scene[470*k:520*k, 820*k:900*k]
    if sky.mean() - road.mean() < 65:
        raise ValueError(f'{run}: missing scene or wrong exposure')
    wires = scene[195*k:265*k, 735*k:864*k]
    center = np.s_[320*k:400*k, 600*k:680*k]
    reticle = (hud[center] - scene[center]) > 75
    if reticle.sum() < 40:
        raise ValueError('Missing crosshair')
    return signature, reticle, wires, {
        'id': run, 'mode': mode, 'size': [w, h],
        'sky': round(float(sky.mean()), 2), 'road': round(float(road.mean()), 2),
        'crosshair_pixels': int(reticle.sum()),
        'repeat_mae': round(float(np.abs(hud[center]-repeat[center]).mean()), 3),
        'wire_horizontal_second_difference': round(float(np.abs(np.diff(wires, n=2, axis=1)).mean()), 3)
    }


def compare(ids):
    if len(ids) != 3:
        raise ValueError('Pass the Off, High and Ultra IDs in that order')
    runs = [read_run(run, mode) for mode, run in enumerate(ids)]
    baseline, mask, wires, stats = runs[0]
    for signature, reticle, sample, result in runs[1:]:
        if signature != baseline:
            raise ValueError('Different modules, arguments or scenarios')
        if np.count_nonzero(mask ^ reticle) > 0.05 * mask.sum():
            raise ValueError('Crosshair footprint changed')
        if any(abs(result[key] - stats[key]) > 3 for key in ('sky', 'road')):
            raise ValueError('Exposure drift')
        if np.abs(sample-wires).mean() < 0.5:
            raise ValueError('No measurable change on wires')
    return [run[3] for run in runs]


if __name__ == '__main__':
    print(json.dumps(compare(sys.argv[1:]), indent=2))
