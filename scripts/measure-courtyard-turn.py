"""Compare automatic-exposure courtyard turns and isolate fixed-exposure fog response."""
import argparse
import json
from pathlib import Path
import re
import runpy

import numpy as np
from PIL import Image

suite = runpy.run_path(str(Path(__file__).with_name('measure-courtyard-reverse.py')))
LUMA = suite['LUMA']
STEPS = [*range(1, 9), *range(7, -9, -1), *range(-7, 1)]
VIEWS = ['ordinary', 'marked'] + [f'turn_{i:02}' for i in range(32)] + [
    'returned', 'cleared', 'close', 'clear_lit', 'clear_dark', 'fog_dark', 'fog_lit', 'clear_restore']


def contrast(rgb):
    # Same non-overlapping box averages as measure-courtyard.ps1.
    y = rgb @ LUMA

    def delta(n):
        tiles = y.reshape(y.shape[0]//n, n, y.shape[1]//n, n).mean(axis=(1, 3))
        return np.mean(np.concatenate([np.abs(np.diff(tiles, axis=i)).ravel() for i in (0, 1)]))

    values = np.sort(y.ravel())
    return np.array([y.mean(), values[len(values)*9//10] - values[len(values)//10], delta(1), delta(4)])


def inspect(run, surface_only=False):
    folder, variant, log, poses, signature, dds = suite['capture'](run, 'turn', VIEWS)
    counts = re.findall(r'^\d+ decals: \d+ permanent, (\d+) dynamic', log, re.M)
    if counts != ['0', '1', '1', '0'] or 'surface=concrete/concrete_floor_02 face=2821 ' not in log:
        raise ValueError(f'{run}: missing or misplaced decal')
    frames, metrics, angles, fog_marks = {}, {}, {}, {}
    # Optional diagnostic for otherwise valid turns whose later fog camera was
    # disturbed. Never treat these 37 images as a complete fog regression.
    names = VIEWS[:VIEWS.index('clear_lit')] if surface_only else VIEWS
    for name, (pos, ang) in zip(names, poses):
        turn = name.startswith('turn_')
        step = STEPS[int(name[-2:])] if turn else 0
        close = name == 'close'
        target = [2300, 4760, 464 if close else 526, 78 if close else 37, 115+5*step, 0]
        actual = list(map(float, (pos+' '+ang).split()))
        if len(actual) != 6 or not np.allclose(actual, target, rtol=0, atol=.01):
            raise ValueError(f'{run}: camera moved during {name}: {actual}, expected {target}')
        with Image.open(folder / (name+'.jpg')) as image:
            if image.size != (1280, 720):
                raise ValueError(f'{run}: unexpected resolution')
            frames[name] = np.asarray(image.crop(suite['ROI']).convert('RGB'))
            if name in ('fog_dark', 'fog_lit'):
                # A permanent mark by the police barrier used to remain visible
                # outside the central flashlight crop even under full fog.
                barrier = np.asarray(image.crop((0, 208, 176, 304)).convert('RGB')) @ LUMA
                background = np.median(frames[name] @ LUMA)
                fog_marks[name] = int((np.abs(barrier - background) > 8).sum())
            if name in ('ordinary', 'close'):
                crop = (360, 230, 1040, 558) if close else (480, 370, 1040, 578)
                metrics[name] = contrast(np.asarray(image.crop(crop).convert('RGB')))
        if turn:
            angles.setdefault(step, []).append(frames[name] @ LUMA)

    def diff(a, b):
        return float(np.abs((frames[a].astype(float) - frames[b]) @ LUMA).mean())

    report = dict(run=run, variant=variant, fogChecked=not surface_only)
    if variant == 'soft':
        source = re.search(r'courtyard-packs[\\/]([a-z0-9-]+)[\\/]soft[\\/]local ', log)
        if not source:
            raise ValueError('Filtered pack source missing')
        report['filteredPack'] = source[1]
    measure = suite['shared']['measure']
    for name in ('marked', 'returned'):
        report[name] = measure(frames['ordinary'], frames[name], frames['cleared'])
    paired = [np.abs(pair[0] - pair[1]).mean() for pair in angles.values() if len(pair) == 2]
    report.update(revisitedViews=len(paired), worstRevisit=round(float(max(paired)), 3),
                  settledRevisit=round(diff('marked', 'returned'), 3))
    if not surface_only:
        report.update(visibleFogMark=fog_marks,
                      flashlight=round(diff('clear_lit', 'clear_dark'), 3),
                      fogFlashlight=round(diff('fog_lit', 'fog_dark'), 3),
                      fogEffect=round(diff('clear_dark', 'fog_dark'), 3),
                      restored=round(diff('clear_lit', 'clear_restore'), 3))
    print(json.dumps(report))
    if any(report[k]['recovered'] <= max(76, report[k]['residual']) for k in ('marked', 'returned')):
        raise ValueError(f'{run}: no clear reversible decal')
    if surface_only:
        return variant, signature, metrics, dds
    if (report['flashlight'] < 1 or report['fogEffect'] < 1 or
            max(report['fogFlashlight'], report['restored']) > report['flashlight'] * .25):
        raise ValueError(f'{run}: inconclusive fog, flashlight or restoration')
    if max(fog_marks.values()) > 16:
        raise ValueError(f'{run}: visible barrier decal in fully opaque fog')
    return variant, signature, metrics, dds


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('first', help='One capture ID, stock when comparing two variants')
    parser.add_argument('candidates', nargs='*', help='Compare one or more enhanced captures against stock')
    parser.add_argument('--bands', action='store_true',
                        help='Require full, plain, flat, tail and soft. Verify isolated channel changes.')
    parser.add_argument('--surface-only', action='store_true',
                        help='Inspect only the first 37 views. Does not validate fog or flashlight.')
    args = parser.parse_args()
    first = inspect(args.first, args.surface_only)
    if not args.candidates and not args.bands:
        return
    if first[0] != 'stock':
        raise ValueError('The first comparison run must use stock')
    samples = {}
    for run in args.candidates:
        variant, signature, metrics, dds = inspect(run, args.surface_only)
        if variant == 'stock' or variant in samples or first[1] != signature:
            raise ValueError('Expected distinct variants with identical modules and scenario')
        samples[variant] = (metrics, dds)
        for view in ('ordinary', 'close'):
            stock, candidate = first[2][view], metrics[view]
            if min(stock) <= 0 or min(candidate) <= 0:
                raise ValueError(f'{view}: empty crop or no contrast')
            print(json.dumps(dict(variant=variant, view=view, metrics=['mean', 'p90-p10', 'delta1', 'delta4'],
                                  stock=stock.round(3).tolist(), candidate=candidate.round(3).tolist(),
                                  ratio=(candidate/stock).round(3).tolist())))
    if args.bands:
        for row in check_bands(samples):
            print(json.dumps(row))


def check_bands(samples):
    if not {'full', 'plain', 'flat', 'tail', 'soft'} <= samples.keys():
        raise ValueError('Missing courtyard band controls')
    full, plain, flat, tail, soft = [samples[k][1] for k in ('full', 'plain', 'flat', 'tail', 'soft')]
    # File names are content hashes. Only the albedo may change in the soft pack.
    if (plain | flat != full or len(plain & flat) != 2 or
            len(tail & plain) != 2 or len(soft & full) != 3 or
            plain - tail != full - soft or not (plain - tail <= flat) or
            not tail.isdisjoint(soft - full)):
        raise ValueError('Unexpected shared DDS assets in the band controls')
    rows = []
    for effect, a, b in [('detail', 'full', 'plain'), ('normal', 'full', 'flat'),
                         ('topMip', 'plain', 'tail'), ('softening', 'soft', 'full')]:
        for view in ('ordinary', 'close'):
            change = samples[a][0][view] - samples[b][0][view]
            rows.append(dict(effect=effect, view=view, delta1=round(float(change[2]), 3),
                             delta4=round(float(change[3]), 3)))
    return rows


if __name__ == '__main__':
    main()
