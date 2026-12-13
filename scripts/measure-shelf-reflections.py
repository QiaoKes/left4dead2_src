"""Separate probe and SSR changes on the same lit shelf in the hotel."""
import json
from pathlib import Path
import re
import runpy
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
SHELF = runpy.run_path(str(HERE / 'measure-remix-shelf.py'))
HOTEL = SHELF['COMPARE']
OFFSETS = (-16, -8, 0, 8, 16, 8, 0, -8, -16)


def validate_poses(log, run):
    rows = [line for line in log.splitlines() if line.startswith(('setpos ', "Wrote 'screenshots/"))]
    poses = []
    for i, line in enumerate(rows):
        if not line.startswith(f"Wrote 'screenshots/vis_{run}_shelf_"):
            continue
        index = len(poses)
        if not i or index >= len(OFFSETS) or not line.startswith(f"Wrote 'screenshots/vis_{run}_shelf_{index}.jpg'"):
            raise ValueError('Unexpected shelf frame')
        pose = rows[i-1].replace(';setang', '').split()
        expected = [2210 + OFFSETS[index], 6280, 2728, 17, 90, 0]
        if len(pose) != 7 or pose[0] != 'setpos' or not np.allclose(
                list(map(float, pose[1:])), expected, atol=.01, rtol=0):
            raise ValueError('Unsettled shelf camera')
        poses.append(expected)
    if len(poses) != len(OFFSETS):
        raise ValueError('Missing shelf frame')


def compare(runs):
    if len(runs) not in (3, 4) or len(set(runs)) != len(runs):
        raise ValueError('Expected distinct off, probe, full and optional confidence captures')
    shots, results = [], []
    modes = [(0, 0, False), (1, 0, False), (1, 1, False), (1, 1, True)]
    for row, (ibl, ssr, debug) in zip(HOTEL['compare'](runs), modes[:len(runs)], strict=True):
        run = row['run']
        folder = HOTEL['PERF'] / ('remix_batch-vis_' + run)
        log = (folder / 'console.log').read_text(encoding='utf-8', errors='replace')
        validate_poses(log, run)
        args, scenario = SHELF['settings'](folder, run)
        flags = f'-dx11ibl {ibl} -dx11ssr {ssr}' + (' -dx11scene 13' if debug else '')
        # Scene diagnostics bypass SMAA, even when the profile selects Ultra.
        aa = 'DX11_SMAA mode=0 size=1280x720 passes=0' if debug else 'DX11_SMAA mode=2 size=1280x720 passes=3'
        settings = f'DX11: quality=3 pbr=1 ibl={ibl} gtao=1 ssgi=1 ssr={ssr} smaa=2'
        if (args.count(flags) != 1 or settings not in (folder / 'game.log').read_text(errors='replace')
                or set(re.findall(r'^DX11_SMAA .+$', log, re.M)) != {aa}):
            raise ValueError('Unexpected reflection profile')
        signature = args.replace(flags, ''), scenario
        if not shots:
            reference = signature
        elif signature != reference:
            raise ValueError('Other settings changed')
        subprocess.run(['node', HERE / 'remix-props.cjs', '--replay', 'original', folder / 'console.log',
                        str(ibl)], check=True, stdout=subprocess.DEVNULL)
        frames, bands = [], []
        for i, dx in enumerate(OFFSETS):
            with Image.open(folder / f'shelf_{i}.jpg') as image:
                if image.size != (1280, 720):
                    raise ValueError('Unexpected resolution')
                # Follow the right bay, away from the pickup on the left.
                # Only compare identical camera positions, never different offsets.
                x = 680 - dx * 5
                frames.append(np.asarray(image.convert('L'), dtype=float)[390:419, x:x+64])
                if dx == 0:
                    strips = SHELF['strips'](image)
                    bands.append(dict(dark=round(float(strips[0].mean()), 3),
                                      left=round(float(strips[1].mean()), 3)))
        frames = np.stack(frames)
        drift = np.abs(frames[:4] - frames[:4:-1]).mean((1, 2))
        results.append(dict(run=run, ibl=ibl, ssr=ssr, confidenceView=debug, center=bands,
                            maxReturn=round(float(drift.max()), 3)))
        shots.append(frames)
    delta = np.abs(np.diff(np.stack(shots[:3]), axis=0)).mean((2, 3)).round(3)
    return dict(offsets=OFFSETS, runs=results, probeMAE=delta[0].tolist(), ssrMAE=delta[1].tolist())


if __name__ == '__main__':
    print(json.dumps(compare(sys.argv[1:]), indent=2))
