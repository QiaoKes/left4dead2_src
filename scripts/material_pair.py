"""Measure a selected material in a single-frame pair with repeat screenshots."""
import argparse
import json
from pathlib import Path
import re
import runpy

import numpy as np
from PIL import Image

capture = runpy.run_path(str(Path(__file__).with_name('compare-render-captures.py')))


def rectangle(shape, box):
    h, w = shape[:2]
    x, y, right, bottom = box
    if not (0 <= x < right <= w and 0 <= y < bottom <= h):
        raise ValueError(f'invalid rectangle {box} for {w}x{h}')
    mask = np.zeros((h, w), dtype=bool)
    mask[y:bottom, x:right] = True
    return mask


def scissor(shape, values):
    enabled, *box = values
    if enabled not in (0, 1):
        raise ValueError('invalid scissor state')
    return rectangle(shape, box) if enabled else np.ones(shape[:2], dtype=bool)


def measure(images, mask):
    def difference(i, j):
        error = np.abs(images[i][mask].astype(np.int16) - images[j][mask])
        return dict(mean=float(error.mean()), p99=float(np.percentile(error, 99)),
                    peak=int(error.max()))
    return dict(pixels=int(mask.sum()), dx9Repeat=difference(0, 1), dx11Repeat=difference(2, 3),
                cross=difference(0, 2), crossRepeat=difference(1, 3))


def constants(a, b):
    # Retain bit differences, including signed zero. Never compare unseen tails.
    left, right = [np.frombuffer(bytes.fromhex(v), '<u4').reshape(-1, 4) for v in (a, b)]
    n = min(len(left), len(right))
    changed = np.flatnonzero((left[:n] != right[:n]).any(axis=1))
    return dict(counts=[len(left), len(right)], changed=changed.tolist())


def review(pair, material, shot, roi):
    if not material.strip() or not re.fullmatch('[a-zA-Z0-9_-]+', shot):
        raise ValueError('expected a material and shot name')
    cameras, traces, images = [], [], []
    for api in ('dx9', 'dx11'):
        folder = pair/api
        log = (folder/'console.log').read_text(encoding='utf8', errors='replace')
        pose = re.findall(r'^setpos (.*?);setang (.*)$', log, re.M)
        if len(pose) != 1:
            raise ValueError(f'{api}: expected one getpos result')
        cameras.append([float(v) for part in pose[0] for v in part.split()])
        for suffix in ('', '_repeat'):
            with Image.open(folder/f'{shot}{suffix}.jpg') as image:
                images.append(np.array(image.convert('RGB')))
        rows = [r for r in capture['records'](folder/f'render-{api}.jsonl', api)
                if r['material'].casefold() == material.casefold()]
        if len({r['frame'] for r in rows}) != 1:
            raise ValueError(f'{api}: expected selected draws in one frame')
        traces.append(rows)
    if len(cameras[0]) != 6 or cameras[0] != cameras[1] or not np.isfinite(cameras).all():
        raise ValueError('missing or inconsistent camera')
    shape = images[0].shape
    if any(img.shape != shape for img in images):
        raise ValueError('screenshot size mismatch')
    target = rectangle(shape, roi)
    if not all(img[target].max() > img[target].min() for img in images):
        raise ValueError('flat material region')
    left, right = traces
    # Keep substitutions and reordering visible in the original strict comparator.
    if list(map(capture['draw_key'], left)) != list(map(capture['draw_key'], right)):
        raise ValueError('draw order or geometry differs, inspect compare-render-captures.py')
    results = []
    for a, b in zip(left, right):
        for r in (a, b):
            if r['viewport'] != [0, 0, shape[1], shape[0]] or r['target'] != '@default':
                raise ValueError('screen-space comparison requires the full default target')
        changed = scissor(shape, a['scissor']) ^ scissor(shape, b['scissor'])
        fields = {k: capture['delta'](k, a[k], b[k]) for k in capture['FIELDS']
                  if k not in ('vc', 'pc') and a[k] != b[k]}
        results.append(dict(dx9=capture['location'](a), dx11=capture['location'](b),
                            differences=fields, vc=constants(a['vc'], b['vc']),
                            pc=constants(a['pc'], b['pc']),
                            scissorPixelsInRegion=int((changed & target).sum()),
                            scissorDifference=measure(images, changed) if changed.any() else None))
    return dict(scope='RGB8 screenshots and matching draw order; pixels may include other passes',
                camera=cameras[0], region=roi, comparison=measure(images, target), draws=results)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pair', type=Path)
    parser.add_argument('--material', required=True)
    parser.add_argument('--shot', required=True, help='basename of NAME.jpg and NAME_repeat.jpg')
    parser.add_argument('--roi', type=int, nargs=4, required=True, metavar=('X', 'Y', 'RIGHT', 'BOTTOM'))
    parser.add_argument('--out', required=True, type=Path)
    args = parser.parse_args()
    result = review(args.pair, args.material, args.shot, args.roi)
    with args.out.open('x', encoding='utf8') as stream:
        json.dump(result, stream, indent=2, allow_nan=False)
    print(result['comparison'])
