"""Replay a fixed model decal sequence. Wire mode alone does not prove a wireframe draw."""
import csv
import json
from pathlib import Path
import re
import sys

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
PHASES = ('before', 'single', 'double', 'wire', 'restored', 'clear')
MODELS = {
    'models/props_doors/checkpoint_door_02.mdl': ((2326, 4770, 501), (530, 110, 750, 536)),
    'models/survivors/survivor_gambler.mdl': ((2300, 4770, 448), (540, 268, 690, 574)),
}


def inspect(log, run):
    if (re.findall(r'^Map: (\S+)', log, re.M) != ['c1m2_streets'] or
            re.search(r'^Unknown command: |AN ERROR HAS OCCURR?ED|column = .* : error |'
                      r'Unable to apply decals|DX11: cannot upload texture', log, re.M)):
        raise ValueError('Unexpected map, script or decal failure')
    if set(re.findall(r'^DX11_SMAA .+$', log, re.M)) != {'DX11_SMAA mode=2 size=1280x720 passes=3'}:
        raise ValueError('Expected DX11 Ultra at 1280x720')
    models = re.findall(r'^PANEL (\S+) \(vector : \(([^)]+)\)\)$', log, re.M)
    if len(models) != 1 or models[0][0] not in MODELS:
        raise ValueError('Missing or unexpected studio model')
    model, origin = models[0]
    if tuple(map(float, origin.split(','))) != MODELS[model][0]:
        raise ValueError('Model moved')
    markers = re.split(r'^(PANEL_\w+|STUDIO_DECAL_END)[ \t]*$', log, flags=re.M)
    if markers[1::2] != ['PANEL_' + phase for phase in PHASES] + ['STUDIO_DECAL_END']:
        raise ValueError('Incomplete or reordered phases')
    for phase, section in zip(PHASES, markers[2:-1:2], strict=True):
        wire = re.findall(r'^"r_modelwireframedecal" = "(\d+)"', section, re.M)
        counts = re.findall(r'^\d+ decals: .+$', section, re.M)
        if wire != [str(int(phase == 'wire'))] or counts != ['0 decals: 0 permanent, 0 dynamic']:
            raise ValueError('Wrong wire mode or BSP decal: ' + phase)
        samples = [line for line in section.splitlines() if line.startswith(('setpos ', "Wrote 'screenshots/"))]
        if len(samples) != 2 or not samples[1].startswith(f"Wrote 'screenshots/vis_{run}_panel_{phase}.jpg'"):
            raise ValueError('Missing or mismatched capture: ' + phase)
        pose = samples[0].replace(';setang', '').split()
        if len(pose) != 7 or pose[0] != 'setpos' or not np.allclose(
                list(map(float, pose[1:])), (2300, 4890, 506, 6, -90, 0), rtol=0, atol=.01):
            raise ValueError('Unsettled camera: ' + phase)
    return model


def metrics(images):
    before, single, double, wire, restored, clear = images

    def diff(a, b):
        return np.abs(a.astype(np.int16) - b).max(axis=2)

    marked = diff(double, before) >= 16
    switched = diff(wire, double) >= 12
    stable = (diff(restored, double) <= 8) & (diff(clear, before) <= 8)
    recovered = marked & switched & stable & (diff(single, before) >= 12)
    count = int(recovered.sum())
    # Count the same pixels through the full sequence. A second projection may
    # replace the first, so never infer two retained decals from the image.
    if count < 300 or count < .3 * marked.sum() or (~stable).sum() >= count:
        raise ValueError('Missing, unstable or uncleared model decal')
    return dict(changed=int(marked.sum()), recovered=count, unstable=int((~stable).sum()),
                singleToDouble=int((diff(single, double) >= 16).sum()))


def projection(log, model):
    name = model.removeprefix('models/')
    if re.search(r'Unable to (?:allocate decal|project decal|append decal)|Invalid decal mesh', log):
        raise ValueError('StudioRender projection failure')
    # These are stock LODs for this camera and profile. A replacement or
    # different root LOD needs its own reference, even if the mark is visible.
    if name == 'survivors/survivor_gambler.mdl':
        build = (85, 18, 15506)
        geometry = [(3, 3651, 14388), (2, 3581, 13722), (1, 3581, 13722)]
    else:
        build = (3, 1, 2346)
        geometry = [(1, 462, 1011)]
    bones, slots, vertices = build
    scratch = slots * 24 + vertices * 12
    events = [line.strip().lower() for line in log.splitlines()
              if line.startswith(('PANEL_', 'STUDIO_DECAL_BUILD ', 'STUDIO_DECAL_ADD '))]
    expected = ['panel_before']
    for i, phase in enumerate(('single', 'double')):
        expected.append(f'studio_decal_build model={name} bones={bones} meshes={slots} vertices={vertices} scratch={scratch}')
        for lod, count, indices in geometry:
            total = indices * (2 if i and indices <= 2048 else 1)
            expected.append(f'studio_decal_add model={name} lod={lod} vertices={count} indices={indices} total_indices={total}')
        expected.append('panel_' + phase)
    expected.extend(['panel_wire', 'panel_restored', 'panel_clear'])
    if events != expected:
        raise ValueError('Mismatched projection, LOD or retained indices')
    return dict(scratchBytes=scratch, projectedVertices=vertices, maxAddedIndices=max(t[2] for t in geometry))


def motion_metrics(frames):
    clean, marked, removed = frames.astype(np.float32)
    # The mark may occupy a different set of pixels in every pose.
    # Use the same pose without it as the control, including after cleanup.
    diff = lambda a, b: np.abs(a-b).max(axis=-1)
    change = diff(marked, clean)
    restored = diff(removed, clean)
    pixels = ((change >= 16) & (restored <= 8)).sum((1, 2))
    unstable = (restored > 8).sum((1, 2))
    motion = diff(clean[1:], clean[:-1]).mean((1, 2))
    reverse = diff(marked[:4], marked[:4:-1]).mean((1, 2))
    if motion.min() < .5 or reverse.max() > 1.5:
        raise ValueError('Frozen or mismatched reverse animation')
    if pixels.min() < 100 or np.any(unstable >= pixels):
        raise ValueError('Missing decal or residual pixels in moving poses')
    return dict(recoveredByPose=pixels.tolist(), maxUnstable=int(unstable.max()),
                maxReturn=round(float(reverse.max()), 4), minMotion=round(float(motion.min()), 4))


def motion_frames(folder, run, block, model):
    if model != 'models/survivors/survivor_gambler.mdl':
        raise ValueError('Expected the survivor animation')
    samples = iter(line.strip() for line in block.splitlines() if line.startswith(
        ('SKIN_', 'setpos ', "Wrote 'screenshots/", 'STUDIO_DECAL_BUILD ', 'STUDIO_DECAL_ADD ')) or
        re.match(r'^\d+ decals:', line))
    frames = []
    for phase in ('clean', 'marked', 'removed'):
        if next(samples, '') != 'SKIN_BEGIN_' + phase:
            raise ValueError('Missing motion phase')
        if phase == 'marked':
            if not next(samples, '').startswith('STUDIO_DECAL_BUILD model=survivors/survivor_gambler.mdl '):
                raise ValueError('Missing moving decal')
            for lod in (3, 2, 1):
                if not next(samples, '').startswith(f'STUDIO_DECAL_ADD model=survivors/survivor_gambler.mdl lod={lod} '):
                    raise ValueError('Missing moving decal LOD')
        for index, step in enumerate((8, 12, 16, 20, 24, 20, 16, 12, 8)):
            if next(samples, '') != f'SKIN_POSE Heal_Self_Standing_06 {step/64:g}':
                raise ValueError('Wrong animation cycle')
            pose = next(samples, '').replace(';setang', '').split()
            if len(pose) != 7 or pose[0] != 'setpos' or not np.allclose(
                    list(map(float, pose[1:])), (2300, 4890, 506, 6, -90, 0), rtol=0, atol=.01):
                raise ValueError('Moving decal camera drift')
            name = f'skin_{phase}_{index}.jpg'
            if not next(samples, '').startswith(f"Wrote 'screenshots/vis_{run}_{name}'"):
                raise ValueError('Missing ' + name)
            with Image.open(folder / name) as image:
                if image.size != (1280, 720) or image.mode != 'RGB':
                    raise ValueError('Unexpected frame format')
                frames.append(np.asarray(image.crop((500, 250, 780, 580))))
        if next(samples, '') != '0 decals: 0 permanent, 0 dynamic':
            raise ValueError('Unexpected BSP decal')
    if list(samples) != ['SKIN_DONE']:
        raise ValueError('Incomplete animation')
    return motion_metrics(np.stack(frames).reshape(3, 9, 330, 280, 3))


def measure(run):
    if not re.fullmatch('[0-9a-f]{10}', run):
        raise ValueError('Expected ten-digit studio_decal ID')
    folder = ROOT / 'build/perf' / ('studio_decal-vis_' + run)

    def read(name):
        return (folder / name).read_text(encoding='utf-8-sig', errors='replace')

    game = read('game.log')
    if (read('exit.txt').strip() != '0' or 'ShaderAPI: connected shaderapidx11.dll' not in game or
            'DX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1 smaa=2' not in game):
        raise ValueError('Incomplete DX11 Ultra capture')
    log = read('console.log')
    start = log.find('SKIN_BEGIN_clean')
    motion = start >= 0
    if motion:
        end = log.index('STUDIO_DECAL_END', start)
        block = log[start:end]
        if re.search(r'AN ERROR HAS OCCURR?ED|column = .* : error |^Unknown command: |'
                     r'Unable to (?:append|project|allocate) decal|Invalid decal mesh', block, re.M):
            raise ValueError('Motion script or projection failure')
        log = log[:start] + log[end:]
    model = inspect(log, run)
    extra = {}
    if '-tracestudiodecals' in read('args.txt') or 'STUDIO_DECAL_BUILD ' in log:
        hashes = list(csv.DictReader(read('studio-hash.csv').splitlines()))
        if (len(hashes) != 1 or Path(hashes[0]['Path']).name != 'studiorender.dll'
                or not re.fullmatch('[A-Fa-f0-9]{64}', hashes[0]['Hash'])):
            raise ValueError('Missing StudioRender digest')
        extra = dict(studioHash=hashes[0]['Hash'], **projection(log, model))
    scenario = read('scenario.txt').replace('jpeg vis_' + run + '_', 'jpeg ')
    if motion:
        if 'studioHash' not in extra:
            raise ValueError('Missing instrumented build')
        extra['motion'] = motion_frames(folder, run, block, model)
        scenario = scenario[:scenario.index('echo SKIN_BEGIN_clean')] + scenario[scenario.index('r_drawparticles 1'):]
    template = (ROOT / 'tests/runtime/studio_decal.txt').read_text(encoding='ascii')
    marker = 'echo PANEL_before'
    if (f'model="{model}"' not in scenario or 'texture="decals/graffiti_helpfood"' not in scenario or
            'mat_force_tonemap_scale 1' not in scenario.splitlines() or marker not in scenario or
            scenario.split(marker, 1)[1].strip() != template.split(marker, 1)[1].strip()):
        raise ValueError('Different material, exposure or projection sequence')
    images = []
    for phase in PHASES:
        with Image.open(folder / f'panel_{phase}.jpg') as image:
            if image.size != (1280, 720) or image.mode != 'RGB':
                raise ValueError('Unexpected format: ' + phase)
            roi = np.asarray(image.crop(MODELS[model][1]))
            if roi.std() < 1 or roi.mean() < 1:
                raise ValueError('Empty model region: ' + phase)
            images.append(roi)
    skipped = re.findall(r'^DX11: skipped (\d+) draws for Wireframe_DX9', game, re.M)
    return dict(run=run, model=model, wireframeDrawsSkipped=sum(map(int, skipped)), **extra, **metrics(images))


if __name__ == '__main__':
    if len(sys.argv) < 2:
        raise SystemExit('Usage: python scripts/measure-studio-decal.py run-id [...]')
    print(json.dumps([measure(run) for run in sys.argv[1:]], indent=2))
