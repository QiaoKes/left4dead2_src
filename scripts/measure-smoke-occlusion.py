"""Measure plume and fire visibility, screen traversal and recovery. No pixel equality across runs."""
import csv
import hashlib
import json
from pathlib import Path
import re
import sys

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / 'tests/runtime/smoke_occlusion.txt').read_text(encoding='ascii')
SIDE = (ROOT / 'tests/runtime/smoke_side.txt').read_text(encoding='ascii').rstrip()
SIDE_SOURCE = SOURCE.replace('echo SMOKE_OCCLUSION_END', SIDE+'\necho SMOKE_OCCLUSION_END')
SIDE_NAMES = re.findall(r'^jpeg (\w+) 100$', SIDE, re.M)
NAMES = re.findall(r'^jpeg (\w+) 100$', SOURCE, re.M)
FIRE = (728, 315, 810, 445)
PLUME = (570, 145, 700, 225)
CEILING = (400, 90, 900, 220)


def sweep_script():
    lines = []
    for phase in ('off', 'on', 'back'):
        if phase == 'off':
            lines.extend(['r_drawparticles 0', 'Test_Wait 0.6'])
        if phase == 'on':
            lines.extend(['r_drawparticles 1', 'Test_Wait 1'])
        for i in (range(12, -1, -1) if phase == 'back' else range(13)):
            lines.extend([f'setpos_exact 2278 {5152-3*i} 448', f'setang_exact -1 {-14+i} 0',
                          'Test_Wait 0.15', 'getpos', f'jpeg sweep_{phase}_{i} 100', 'Test_Wait 0.1'])
    return '\n'.join(lines)


SWEEP_SOURCE = SIDE_SOURCE.replace('echo SMOKE_OCCLUSION_END', sweep_script()+'\necho SMOKE_OCCLUSION_END')
SWEEP_NAMES = re.findall(r'^jpeg (sweep_\w+) 100$', SWEEP_SOURCE, re.M)


def sweep_metrics(frames):
    result = {}
    for phase in ('on', 'back'):
        peaks, responses = [], []
        for i in range(13):
            delta = frames[f'sweep_{phase}_{i}'] - frames[f'sweep_off_{i}']
            peaks.append(ceiling_step(delta))
            responses.append(float(np.abs(delta).mean()))
        if min(responses) < 1:
            raise ValueError('Missing moving smoke: ' + phase)
        result[phase] = dict(medianStep=float(np.median(peaks)), maxStep=max(peaks),
                             peakByView=peaks, minResponse=round(min(responses), 3))
    return result


def ceiling_step(image):
    # Diagnostic only. The DX9 reference also cuts through the upper plume.
    delta = np.diff(image[..., 0]-image[..., 2], axis=0)
    return int((delta > 10).sum(axis=1).max())


def smoke_binding(args, log):
    test = re.search(r'-vpk "[^"]*[\\/]fixtures[\\/]smoke-fade-(12|24)[\\/]pak01"', args)
    if '-readonlyaddons ' in args:
        mount = re.search(r'^Addons: read-only list .*accepted=2 skipped=0$', log, re.M)
        if not mount:
            raise ValueError('Missing read-only smoke mount')
        # Menu probes may read the stock material before the addon list is mounted.
        log = log[mount.end():]
    winners = [w.replace('\\', '/').lower() for w in re.findall(
        r'^VPK_SOURCE file=materials\\particle\\smoke1\\smoke1\.vmt winner="([^"]+)"', log, re.M)]
    if '-readonlyaddons ' in args:
        if ('-vpk ' in args or '-localbaseline' in args or '-dx11quality 3 ' not in args or
                '-dx11traceparticles' not in args or '-shaderapi ' in args or
                not winners or not all(w.endswith('/source/addons/legacy.vpk') for w in winners) or
                not re.search(r'^VPK_SOURCE file=materials\\particle\\smoke1\\smoke1\.vmt shadowed=".*\\source\\addons\\candidate\.vpk"$', log, re.M)):
            raise ValueError('Incomplete legacy smoke precedence')
        distance = 12
    elif '-vpk ' in args:
        if not test or args.count('-vpk ') != 1 or '-dx11quality 3 ' not in args or '-shaderapi ' in args:
            raise ValueError('Unexpected smoke overlay')
        distance = int(test[1])
        if not winners or not all(w.endswith(f'/smoke-fade-{distance}/pak01_dir.vpk') for w in winners):
            raise ValueError('Unexpected smoke source')
    else:
        distance = 0
        if '-tracevpk ' in args and (not winners or not all(w.endswith('/left4dead2/pak01_dir.vpk') for w in winners)):
            raise ValueError('Missing stock smoke source')
    if test or '-dx11traceparticles' in args:
        enabled = int(distance != 0)
        expect = (f'DX11_PARTICLE material=particle/smoke1/smoke1 shader=Spritecard readonly=1 '
                  f'depthblend={enabled} scale={distance or 50} snapshot={enabled} fade={distance} inverse=0 dual=0 frames=0')
        if (expect not in log.splitlines() or
                'material=particle/fire_burning_character/fire_env_fire shader=Spritecard readonly=1 depthblend=1 scale=16 snapshot=1 fade=16 ' not in log):
            raise ValueError('Missing smoke or fire depth binding')
    return distance


def fast_source():
    template = (ROOT / 'tests/runtime/smoke_fast.txt').read_text(encoding='ascii').rstrip()
    lines = []
    for direction, y, sign in [('out', 5092, -1), ('back', 5012, 1)]:
        lines.append(f'script ::fastMove = {{start=Time(),y={y},dir={sign}}}')
        for i in range(48):
            lines.extend([f'script printl("FAST_SCREEN {direction} {i} "+(Time()-fastMove.start)+" "+fastScreen.GetOrigin().y)',
                          'getpos', f'jpeg fast_{direction}_{i:02} 100', *(['Test_RunFrame'] * 3)])
        lines.append('Test_Wait 0.5')
    kill = 'ent_fire smoke_screen Kill'
    return SOURCE.replace(kill, template.replace('// FAST_SAMPLES', '\n'.join(lines))+'\n'+kill)


def fast_metrics(log, hot):
    rows = re.findall(r'^FAST_SCREEN (\w+) (\d+) (\S+) (\S+)$', log, re.M)
    if [(d, int(i)) for d, i, _, _ in rows] != [(d, i) for d in ('out', 'back') for i in range(48)]:
        raise ValueError('Incomplete fast screen sequence')
    result = {}
    for direction, start, sign in [('out', 5092, -1), ('back', 5012, 1)]:
        t, y = np.array([(float(t), float(y)) for d, _, t, y in rows if d == direction]).T
        travel = sign * (y-start)
        if (not np.isfinite([t, y]).all() or t[0] != 0 or np.any(np.diff(t) < 0) or
                np.any(np.diff(travel) < 0) or travel[0] != 0 or travel[-1] != 80 or
                len(np.unique(y)) < 6 or np.max(np.abs(travel-np.minimum(240*t, 80))) > 8.1):
            raise ValueError('Unexpected fast screen trajectory: '+direction)
        # Interpolation can lag server coordinates. Compare settled endpoints and
        # look for a partial reveal between them without requiring tick alignment.
        values = np.array([hot[f'fast_{direction}_{i:02}'] for i in range(48)])
        reveal = values if direction == 'out' else values[::-1]
        partial = np.where((reveal > .10) & (reveal < .65))[0]
        if (not np.isfinite(values).all() or reveal[0] > .05 or reveal[-1] < .35 or
                not np.all(values[-8:] >= .35 if direction == 'out' else values[-8:] <= .05) or
                not len(partial) or np.any(reveal[partial[0]:] <= .05)):
            raise ValueError(f'Incomplete fast reveal: {direction} {values}')
        result[direction] = dict(positions=len(np.unique(y)), arrival=float(t[travel == 80][0]),
                                 partialFrames=len(partial),
                                 settledMin=float(values[-8:].min()), settledMax=float(values[-8:].max()))
    return result


def metrics(crops):
    def delta(a, b):
        return float(np.abs(crops[a][0] - crops[b][0]).mean())

    def coverage(image):
        r, g, b = np.moveaxis(image, -1, 0)
        return float(((r > 120) & (r-b > 70) & (g > 44)).mean())

    hot = {k: round(coverage(v[0]), 4) for k, v in crops.items()}
    opens = ['out_4', 'open', 'revealed', 'restored']
    blocked = ['covered', 'back_4', 'covered_return']
    visible = min(hot[k] for k in opens)
    leak = max(hot[k]-hot['covered_clear'] for k in blocked)
    cover_delta = max(delta(k, 'covered_clear') for k in blocked)
    plume = float(np.abs(crops['revealed'][1] - crops['cleared'][1]).mean())
    if visible < .35 or hot['clear'] > .05:
        raise ValueError(f'Fire missing or control contaminated: {hot}')
    if hot['covered_clear'] > .05 or leak > .05 or cover_delta > 12:
        raise ValueError(f'Covered fire remained visible: {leak}, {cover_delta}')
    if (max(hot['out_0'], hot['back_3']) > .05 or
            not all(.10 < hot[k] < .65 for k in ('out_1', 'back_2')) or
            min(hot['out_2'], hot['back_1']) < .35):
        raise ValueError(f'Expected a partial reveal in both directions: {hot}')
    if hot['cleared'] > .05 or delta('clear', 'cleared') > 12:
        raise ValueError('Unexpected residual after disabling particles')
    if plume < 2:
        raise ValueError('No overhead plume response')
    ceiling = {k: ceiling_step(crops[k][2]) for k in ('clear', 'restored', 'cleared')}
    active = [k for k in NAMES if k not in ('clear', 'covered_clear', 'cleared')]
    # End before the top of the prop (y=166) so movement cannot create a smoke edge.
    peaks = [ceiling_step(crops[k][2][:75]) for k in active]
    response = [np.abs(crops[k][1] - crops['cleared'][1]).mean() for k in active]
    return dict(warmFraction=hot, maxCoveredDelta=round(cover_delta, 3), ceilingRowPixels=ceiling,
                activeFrames=len(active), medianStep=float(np.median(peaks)), maxStep=max(peaks),
                medianPlume=round(float(np.median(response)), 3),
                residual=round(delta('clear', 'cleared'), 3), plumeDelta=round(plume, 3))


def side_metrics(frames):
    # Measure only the upper plume after the moving prop is gone.
    base = frames['side_off']
    active = [frames[k] for k in SIDE_NAMES if k not in ('side_off', 'side_clear')]
    residual = float(np.abs(frames['side_clear']-base).mean())
    responses = [float(np.abs(im-base).mean()) for im in active]
    if residual > 2 or min(np.median(responses), responses[-1]) < 2:
        raise ValueError('Missing side plume, failed recovery or contaminated control')
    peaks = [ceiling_step(im) for im in active]
    return dict(activeFrames=len(active), medianStep=float(np.median(peaks)), maxStep=max(peaks),
                medianPlume=round(float(np.median(responses)), 3), residual=round(residual, 3),
                clearStep=ceiling_step(base), restoredDelta=round(responses[-1], 3))


def verify_legacy(folder):
    expected = {
        'addons/legacy.vpk': 'fb647577b21862c52bc0dc7c6b282755108a824068c682310f832ce665fce22c',
        'addons/candidate.vpk': '519d58e529f9791ce1299ab74c17167e61cf06724b2c7a497e9c9221d8a26ae3',
    }
    source = folder / 'source'
    addonlist = (source / 'addonlist.txt').read_bytes()
    if addonlist.strip() != b'"AddonList" { "legacy.vpk" "1" "candidate.vpk" "1" }':
        raise ValueError('Changed legacy addon list')
    expected['addonlist.txt'] = hashlib.sha256(addonlist).hexdigest()
    actual = {p.relative_to(source).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
              for p in source.rglob('*') if p.is_file()}
    if actual != expected:
        raise ValueError('Unexpected legacy smoke fixture contents')
    for stage in ('before', 'after'):
        with (folder / f'source-{stage}.csv').open(encoding='utf-8-sig') as file:
            rows = list(csv.DictReader(file))
        if len(rows) != len(expected) or {Path(r['Path']).relative_to(source).as_posix(): r['Hash'].lower()
                                         for r in rows} != expected:
            raise ValueError('Modified smoke fixture')


def roof_metrics(frames):
    active = [frames[f'roof_{i}'] for i in range(8)] + [frames['roof_return']]
    base = frames['roof_off']
    if base[0].mean() < 100:
        raise ValueError('Expected a bright sky behind the smoke')
    result = {}
    for i, name in enumerate(('smoke', 'fire')):
        residual = float(np.abs(frames['roof_clear'][i] - base[i]).mean())
        deltas = [float(np.abs(frame[i] - base[i]).mean()) for frame in active]
        if residual > 2 or min(deltas) <= max(2, 3*residual):
            raise ValueError('Lost roof effect or contaminated control: ' + name)
        result[name] = dict(residual=round(residual, 3), medianResponse=round(float(np.median(deltas)), 3),
                            minResponse=round(min(deltas), 3), restored=round(deltas[-1], 3))
    return result


def sun_metrics(frames):
    # Match the central solar sprite independently of the skybox colour.
    delta = lambda a, b: float(np.abs(frames[a] - frames[b]).mean())
    disabled = delta('sun_clear', 'sun_disabled')
    enabled = delta('sun_enabled', 'sun_disabled')
    drift = max(delta('sun_enabled', 'sun_clear'), delta('sun_off', 'sun_clear'))
    response = [delta('sun_off', f'sun_{i}') for i in range(6)] + [delta('sun_off', 'sun_return')]
    if drift > 2 or min(response) <= max(2, 3*drift):
        raise ValueError('Missing sun-aligned smoke or unstable background')
    return dict(sunToggle=round(min(disabled, enabled), 3), drift=round(drift, 3),
                visibleSun=min(disabled, enabled) > max(1, 3*drift),
                minSmoke=round(min(response), 3), medianSmoke=round(float(np.median(response)), 3))


def capture(run):
    if not re.fullmatch(r'[a-f0-9]{10}', run):
        raise ValueError('Expected ten-digit capture suffix')
    roof = ROOT / 'build/perf' / ('smoke_roof-vis_'+run)
    folder = roof if roof.is_dir() else ROOT / 'build/perf' / ('smoke_occlusion-vis_'+run)

    def read(name):
        return (folder / name).read_text(encoding='utf-8-sig', errors='replace')

    args = read('args.txt')
    quality = re.search(r'-dx11quality ([0-3])\b', args)
    backend = 'shaderapidx9.dll' if '-shaderapi shaderapidx9.dll' in args else 'shaderapidx11.dll'
    if (not quality or '-pbrpackroot ' in args or '-nomouse' not in args or
            f'-testscript vis_{run}.txt' not in args or
            'ShaderAPI: connected '+backend not in read('game.log') or read('exit.txt').strip() != '0'):
        raise ValueError('Expected isolated smoke preset and a clean exit')
    scenario = read('scenario.txt').replace('jpeg vis_'+run+'_', 'jpeg ').strip()
    roof_run = folder == roof
    fast = not roof_run and 'jpeg fast_out_00 ' in scenario
    if fast:
        scenario = scenario.replace(fast_source().strip(), SOURCE.strip())
    sweep = scenario == SWEEP_SOURCE.strip()
    side = sweep or scenario == SIDE_SOURCE.strip()
    source = (ROOT / 'tests/runtime/smoke_roof.txt').read_text(encoding='ascii') if roof_run else SOURCE
    sun = roof_run and 'jpeg sun_clear ' in scenario
    if sun:
        extra = (ROOT / 'tests/runtime/smoke_sun.txt').read_text(encoding='ascii').rstrip()
        source = source.replace('echo SMOKE_ROOF_END', extra + '\necho SMOKE_ROOF_END')
    if (roof_run or not side) and scenario != source.strip():
        raise ValueError('Changed scenario or capture order')
    log = read('console.log')
    if '-readonlyaddons ' in args:
        verify_legacy(folder)
    if (side or roof_run or fast) and ('DX11_SMAA mode=2 size=1280x720 passes=3' not in log.splitlines() or
                 '-dx11traceparticles' not in args or '-tracevpk ' not in args or quality[1] != '3'):
        raise ValueError('Missing side-view diagnostics')
    markers = ['SCREEN_READY models/props/cs_office/vending_machine.mdl', 'PLUME_READY true',
               'FLAME_READY true', 'SMOKE_OCCLUSION_END']
    if roof_run:
        markers = ['Map: c1m1_hotel', 'ROOF_PLUME true', 'SMOKE_ROOF_END']
    if sun:
        markers.append('SUN_PLUME true')
        dirs = re.findall(r'^SUN_DIR \(vector : \(([^)]+)\)\)', log, re.M)
        if len(dirs) != 1 or not np.allclose(list(map(float, dirs[0].split(','))),
                                             [-.847101, -.489074, .207912], atol=.001, rtol=0):
            raise ValueError('Unexpected hotel sun direction')
    if (any(marker not in log for marker in markers) or re.search(r'AN ERROR HAS OCCURR?ED|column = \(\d+\) : error ', log) or
            re.search(r'^(Unknown command: |DX11: cannot upload texture)', log, re.M) or
            (backend == 'shaderapidx11.dll' and 'DX11: first particle depth fade ' not in log)):
        raise ValueError('Incomplete smoke fixture')
    poses = re.findall(r'^setpos (.+);setang (.+)$', log, re.M)
    names = NAMES + SIDE_NAMES if side else NAMES
    if roof_run:
        names = re.findall(r'^jpeg (\w+) 100$', source, re.M)
    if sweep:
        names = names + SWEEP_NAMES
    if fast:
        names = re.findall(r'^jpeg (\w+) 100$', fast_source(), re.M) + names[len(NAMES):]
    if sweep or roof_run or fast:
        written = re.findall(r"^Wrote 'screenshots/vis_" + run + r"_(\w+)\.jpg'", log, re.M)
        if written != names:
            raise ValueError('Incomplete smoke sweep or wrong frame order')
    if len(poses) != len(names):
        raise ValueError('Incomplete camera record')
    frames, sides, moving, solar = {}, {}, {}, {}
    for k, (pos, ang) in zip(names, poses):
        actual = list(map(float, (pos+' '+ang).split()))
        target = [2278, 5152, 510, -1, -14, 0] if k in SIDE_NAMES else [2270.051514, 5111.726562, 510.03125, 5, 0, 0]
        if roof_run:
            target = [610, 5632, 3010, -6, 90, 0]
        if k.startswith('sun_'):
            target = [610, 5632, 3080, -12, -150, 0]
        if k in SWEEP_NAMES:
            i = int(k.split('_')[-1])
            target = [2278, 5152-3*i, 510, -1, -14+i, 0]
        if len(actual) != 6 or not np.allclose(actual, target, atol=.01, rtol=0):
            raise ValueError('Camera moved: '+k)
        with Image.open(folder / (k+'.jpg')) as im:
            if im.size != (1280, 720) or im.mode != 'RGB':
                raise ValueError('Unexpected screenshot layout')
            if k.startswith('sun_'):
                solar[k] = np.asarray(im.crop((584, 304, 696, 416)), dtype=np.float32)
                continue
            if roof_run:
                frames[k] = tuple(np.asarray(im.crop(box), dtype=np.float32)
                                  for box in ((585, 85, 785, 350), (738, 436, 833, 556)))
                continue
            if k in SWEEP_NAMES:
                moving[k] = np.asarray(im.crop((410, 130, 950, 260)), dtype=np.float32)
                continue
            if k in SIDE_NAMES:
                sides[k] = np.asarray(im.crop((410, 130, 950, 260)), dtype=np.float32)
                continue
            frames[k] = tuple(np.asarray(im.crop(box), dtype=np.float32) for box in (FIRE, PLUME, CEILING))
    hashes = {Path(row['Path']).name: row['Hash'] for row in csv.DictReader(read('hashes.csv').splitlines())}
    if len(hashes) != 6 or not all(re.fullmatch('[0-9A-Fa-f]{64}', h) for h in hashes.values()):
        raise ValueError('Incomplete module hashes')
    result = dict(run=run, backend=backend, quality=int(quality[1]), fade=smoke_binding(args, log), **(roof_metrics(frames) if roof_run else metrics(frames)))
    if sweep:
        result['sweep'] = sweep_metrics(moving)
    if sun:
        result['sun'] = sun_metrics(solar)
    if fast:
        result['fast'] = fast_metrics(log, result['warmFraction'])
    if side:
        result['side'] = side_metrics(sides)
    if '-readonlyaddons ' in args:
        result['legacyOverride'] = True
    return result, hashes


def main(runs):
    if not runs:
        raise ValueError('Supply smoke_occlusion or smoke_roof capture suffixes')
    reference = None
    for run in runs:
        result, hashes = capture(run)
        if reference and reference != hashes:
            raise ValueError('Mismatched staged build')
        reference = hashes
        print(json.dumps(result))


if __name__ == '__main__':
    main(sys.argv[1:])
