"""Verify same-build courtyard captures and compare directional floor responses."""
import argparse
import csv
import json
from pathlib import Path, PureWindowsPath
import re
import runpy

import numpy as np
from PIL import Image

shared = runpy.run_path(str(Path(__file__).with_name('measure-courtyard-light.py')))
ROI = shared['ROI']
CHANNELS = {'stock': None, 'full': (1, 1), 'flat': (0, 1), 'constant': (1, 0)}
TURN_CHANNELS = {**CHANNELS, 'plain': (1, 1), 'tail': (1, 1), 'soft': (1, 1)}
NAMES = ['before', 'west', 'west_off', 'east', 'east_off', 'flash', 'flash_restore']
LUMA = np.array([.2126, .7152, .0722])


def hashes(path):
    with path.open(encoding='utf-8-sig', newline='') as source:
        return {PureWindowsPath(row['Path']).name: row['Hash'].lower() for row in csv.DictReader(source)}


def shared_motion(folder, poses):
    # Real +moveright steps depend on frame time. Compare only the first 48
    # world units, before props enter the floor crop. Interpolate means, never pixels.
    x, means = [], []
    for i, (pos, _) in enumerate(poses):
        px, py, _ = map(float, pos.split())
        if abs(py - 4760 - (px - 2260) * np.tan(np.radians(25))) > .1:
            raise ValueError('Off-axis motion')
        x.append(px)
        with Image.open(folder / f'sweep_{i:02}.jpg') as image:
            floor = np.asarray(image.crop((480, 440, 800, 600)).convert('RGB'))
            means.append(float(floor.mean(axis=(0, 1)) @ LUMA))
    if not 2259.9 <= x[0] <= 2261 or x[-1] < 2308:
        raise ValueError('Missing common sweep segment')
    route = np.interp(np.arange(2264, 2309, 4), x, means)
    return dict(maxStepLuma=round(float(np.abs(np.diff(route)).max()), 3),
                maxSampleGap=round(float(max(b-a for a, b in zip(x, x[1:]) if a < 2308)), 3))


def capture(run, scene, expected):
    if not re.fullmatch('[0-9a-f]{10}', run):
        raise ValueError('Expected a ten-digit capture ID')
    folder = shared['PERF'] / (f'courtyard_{scene}-vis_' + run)
    variant = (folder / 'variant.txt').read_text().strip().lower()
    channels = (TURN_CHANNELS if scene in ('turn', 'motion') else CHANNELS)[variant]
    log = (folder / 'console.log').read_text(encoding='utf-8', errors='replace')
    game = (folder / 'game.log').read_text(encoding='utf-8', errors='replace')
    if ((folder / 'exit.txt').read_text().strip() != '0' or
            'ShaderAPI: connected shaderapidx11.dll' not in game or
            f'COURTYARD_{scene.upper()}_END' not in log or
            re.search(r'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error |^Unknown command: |DX11: cannot upload texture', log, re.M)):
        raise ValueError(f'{run}: incomplete DX11 capture')
    material = 'concrete/concrete_floor_02'
    draws = re.findall(rf'^DX11_PBR draw={material} (.*)$', log, re.M)
    dds = set()
    if f'DX11_TEXTURE name={material} ' not in log:
        raise ValueError(f'{run}: floor not traced')
    if channels:
        assets = hashes(folder/'pack.csv')
        dds = {k for k in assets if k.endswith('.dds')}
        detail = variant not in ('plain', 'tail')
        if len(dds) != 1 + int(detail) + sum(channels) or any(k != assets[k]+'.dds' for k in dds):
            raise ValueError(f'{run}: inconsistent content-addressed DDS hashes')
        n, rough = channels
        pattern = rf'normal={n} orm=0 ibl=1 .*bc5={n} roughness_map={rough} kind=world'
        if (not draws or not all(re.search(pattern, draw) for draw in draws) or
                not re.search(rf'^PBR_PACK material={material} .*digest=crc32:ba497290', log, re.M) or
                bool(re.search(rf'^DX11_DETAIL material={material} ', log, re.M)) != detail or
                (detail and not re.search(rf'^DX11_DETAIL material={material} .*factor=0.360 linear=1', log, re.M))):
            raise ValueError(f'{run}: unexpected PBR channels, detail or probe')
    elif draws or f'PBR_PACK material={material} ' in log:
        raise ValueError(f'{run}: enhanced stock floor')
    if scene == 'turn' and variant in ('plain', 'tail', 'soft'):
        expected_pack = {'plain': '2k-plain', 'tail': '1k-plain', 'soft': 'soft'}[variant]
        if not re.search(rf'^PBR_PACK material={material} root=.*[\\/]{expected_pack}[\\/]local ', log, re.M):
            raise ValueError(f'{run}: wrong pack directory')
    poses = re.findall(r'^setpos (.+);setang (.+)$', log, re.M)
    if (len(poses) != len(expected) or
            re.findall(rf"^Wrote 'screenshots/vis_{run}_(\w+)\.jpg'", log, re.M) != expected):
        raise ValueError(f'{run}: incomplete or reordered camera sequence')
    modules = hashes(folder/'hashes.csv')
    if len(modules) != 6 or not all(re.fullmatch('[a-f0-9]{64}', h) for h in modules.values()):
        raise ValueError(f'{run}: incomplete module hashes')
    scenario = (folder/'scenario.txt').read_text().replace('vis_'+run+'_', '')
    return folder, variant, log, poses, (modules, scenario), dds


def inspect(run):
    expected = NAMES + [f'sweep_{i:02}' for i in range(32)]
    folder, variant, log, poses, signature, dds = capture(run, 'reverse', expected)
    if re.findall(r'^REVERSE_(\w+)', log, re.M) != ['WEST', 'EAST', 'FLASH']:
        raise ValueError(f'{run}: missing or reordered light phases')
    frames = []
    for name, (pos, ang) in zip(NAMES, poses):
        pose = list(map(float, (pos+' '+ang).split()))
        if len(pose) != 6 or not np.allclose(pose, [2300, 4760, 526, 37, 115, 0], rtol=0, atol=.01):
            raise ValueError(f'{run}: camera moved during {name}')
        with Image.open(folder / (name+'.jpg')) as image:
            if image.size != (1280, 720):
                raise ValueError(f'{run}: unexpected resolution')
            frames.append(np.asarray(image.crop(ROI).convert('RGB')))
    report = dict(run=run, variant=variant, roi=ROI, sweep=shared['sweep'](folder, poses[7:]))
    report["commonMotion"] = shared_motion(folder, poses[7:])
    responses = {}
    for index in (1, 3, 5):
        name = NAMES[index]
        before, active, after = frames[index-1:index+2]
        stats = shared['measure'](before, active, after)
        signed = (active.astype(float) - .5 * (before.astype(float) + after)) @ LUMA
        stats['signedLuma'] = round(float(signed.mean()), 3)
        responses[name] = signed
        report[name] = stats
    return report, responses, signature, dds


def verify(report, responses):
    for name in responses:
        stats = report[name]
        # In this coop start the player's flashlight is already on at spawn.
        direction = -1 if name == 'flash' else 1
        if (stats['recovered'] * 1000 < responses[name].size or stats['recovered'] <= stats['residual']
                or direction * stats['signedLuma'] <= 0):
            raise ValueError(f"{report['run']}: missing reversible {name} response")
    if np.abs(responses['west'] - responses['east']).mean() < 1:
        raise ValueError(f"{report['run']}: indistinguishable lighting directions")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runs', nargs='+', metavar='capture-id')
    parser.add_argument('--matrix', action='store_true', help='Require the four same-build variants')
    args = parser.parse_args()
    baseline = None
    samples, packs = {}, {}
    for run in args.runs:
        report, responses, signature, dds = inspect(run)
        print(json.dumps(report))
        verify(report, responses)
        if baseline is not None and signature != baseline:
            raise ValueError('Mismatched modules or camera scripts')
        baseline = signature
        variant = report['variant']
        if variant in samples:
            raise ValueError(f'Duplicate variant: {variant}')
        samples[variant] = responses
        packs[variant] = dds
    if args.matrix and samples.keys() != CHANNELS.keys():
        raise ValueError('Expected stock, full, flat and constant')
    if args.matrix and (packs['full'] != packs['flat'] | packs['constant'] or
                        len(packs['flat'] & packs['constant']) != 2):
        raise ValueError('Controls must share the same albedo and detail, each omitting one channel')
    if 'full' in samples:
        for other in ('flat', 'constant'):
            if other not in samples:
                continue
            # Difference of signed responses cancels the base color and baked lighting.
            diffs = {k: samples['full'][k] - samples[other][k] for k in samples['full']}
            # Suppress isolated JPEG changes. Count a block only where BOTH
            # directional differences reach half a display code on average.
            west, east = [diffs[k].reshape(60, 4, 80, 4).mean(axis=(1, 3)) for k in ('west', 'east')]
            overlap = (np.abs(west) >= .5) & (np.abs(east) >= .5)
            print(json.dumps(dict(control=other, responsiveBlocks=int(overlap.sum()),
                                  reversedBlocks=int((overlap & (west * east < 0)).sum()),
                                  rmsLuma={k: round(float(np.sqrt(np.mean(d*d))), 3) for k, d in diffs.items()},
                                  westEastCorrelation=round(float(np.corrcoef(
                                      diffs['west'].ravel(), diffs['east'].ravel())[0, 1]), 3))))


if __name__ == '__main__':
    main()
