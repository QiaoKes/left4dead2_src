"""Replay a fixed model decal sequence. Wire mode alone does not prove a wireframe draw."""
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
    model = inspect(read('console.log'), run)
    scenario = read('scenario.txt').replace('jpeg vis_' + run + '_', 'jpeg ')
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
    return dict(run=run, model=model, wireframeDrawsSkipped=sum(map(int, skipped)), **metrics(images))


if __name__ == '__main__':
    if len(sys.argv) < 2:
        raise SystemExit('Usage: python scripts/measure-studio-decal.py run-id [...]')
    print(json.dumps([measure(run) for run in sys.argv[1:]], indent=2))
