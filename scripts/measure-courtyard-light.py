"""Measure reversible changes in the fixed courtyard view. No visual-quality verdict."""
import argparse
import json
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image

PERF = Path(__file__).resolve().parents[1] / 'build/perf'
ROI = (480, 240, 800, 480)


def measure(before, active, after):
    def delta(img):
        return np.abs(img.astype(np.int16) - before).max(axis=2)

    on, off = delta(active), delta(after)
    # JPEG and small temporal changes are present even at quality 100.
    # Count only pixels with a clear response and subsequent recovery.
    changed = on >= 12
    recovered = changed & (off <= 4)
    return dict(changed=int(changed.sum()), recovered=int(recovered.sum()),
                residual=int((off >= 12).sum()), meanOn=round(float(on.mean()), 3),
                meanOff=round(float(off.mean()), 3))


def sweep(folder, poses):
    x, luminance = [], []
    for i, (pos, angles) in enumerate(poses):
        pose = list(map(float, (pos+' '+angles).split()))
        if (len(pose) != 6 or not np.isfinite(pose).all() or
                not np.allclose(pose[2:], [500,19,115,0], rtol=0, atol=.01)):
            raise ValueError('Invalid sweep camera')
        x.append(pose[0])
        with Image.open(folder / f'sweep_{i:02}.jpg') as image:
            if image.size != (1280, 720):
                raise ValueError('Unexpected sweep resolution')
            # Keep the oblique sample below the wall and above the HUD.
            floor = np.asarray(image.crop((480, 440, 800, 600)).convert('RGB'))
            luminance.append(float(floor.mean(axis=(0, 1)) @ [.2126, .7152, .0722]))
    if min(np.diff(x)) < 0 or x[-1]-x[0] < 10:
        raise ValueError('Incomplete lateral movement')
    return dict(distanceX=round(x[-1]-x[0], 2), uniqueX=len(set(x)),
                maxMeanLumaChange=round(float(np.max(np.abs(np.diff(luminance)))), 3))


def inspect(run):
    if not re.fullmatch('[0-9a-f]{10}', run):
        raise ValueError('Expected a ten-digit capture ID')
    folder = PERF / ('courtyard_light-vis_' + run)
    log = (folder / 'console.log').read_text(encoding='utf-8', errors='replace')
    if (folder / 'exit.txt').read_text().strip() != '0' or 'COURTYARD_LIGHT_END' not in log:
        raise ValueError('Incomplete scene')
    if re.search(r'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Unknown command: ', log, re.M):
        raise ValueError('Scenario command failed')
    phases = re.findall(r'^COURTYARD_((?:DECAL|PROJECT)_(?:ON|OFF))\s*$', log, re.M)
    if phases != ['DECAL_ON', 'DECAL_OFF', 'PROJECT_ON', 'PROJECT_OFF']:
        raise ValueError('Missing or reordered scenario phases')
    poses = re.findall(r'^setpos (.+);setang (.+)$', log, re.M)
    if len(poses) != 40:
        raise ValueError('Expected eight fixed views and 32 sweep frames')
    counts = re.findall(r'^(\d+) decals: (\d+) permanent, (\d+) dynamic', log, re.M)
    if len(counts) != 3:
        raise ValueError('Missing before, active or cleared decal counts')
    dynamic = [int(row[2]) for row in counts]
    for pos, angles in poses[:8]:
        actual = list(map(float, (pos+' '+angles).split()))
        if len(actual) != 6 or not np.allclose(actual, [2300,4760,526,37,115,0], rtol=0, atol=.01):
            raise ValueError('Unsettled camera')
    frames = {}
    for name in ('before', 'decal', 'clear', 'side', 'reload', 'side_off', 'project', 'project_off'):
        with Image.open(folder / f'surface_{name}.jpg') as image:
            if image.size != (1280, 720):
                raise ValueError('Unexpected resolution')
            frames[name] = np.asarray(image.crop(ROI).convert('RGB'))
    return dict(run=run, roi=ROI, dynamicDecals=dynamic, sweep=sweep(folder, poses[8:]),
                decal=measure(frames['before'], frames['decal'], frames['clear']),
                dynamic=measure(frames['clear'], frames['side'], frames['side_off']),
                reloaded=measure(frames['clear'], frames['reload'], frames['side_off']),
                projector=measure(frames['side_off'], frames['project'], frames['project_off']))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runs', nargs='+', metavar='capture-id')
    parser.add_argument('--require-effects', action='store_true',
                        help='Require temporary decal counts and reversible changes in the floor region.')
    args = parser.parse_args()
    failures = []
    for run in args.runs:
        report = inspect(run)
        print(json.dumps(report))
        if args.require_effects:
            if report['dynamicDecals'] != [0, 1, 0]:
                failures.append(f'{run}: unexpected dynamic decal counts')
            for name in ('decal', 'dynamic', 'reloaded', 'projector'):
                effect = report[name]
                # At least 0.1% of the crop must respond. Isolated noisy
                # pixels cannot validate an entire projected light or decal.
                area = (ROI[2]-ROI[0]) * (ROI[3]-ROI[1])
                if effect['recovered'] * 1000 < area or effect['recovered'] <= effect['residual']:
                    failures.append(f'{run}: no clear reversible {name} response')
    if failures:
        sys.exit('\n'.join(failures))
