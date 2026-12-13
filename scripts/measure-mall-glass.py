"""Verify the mall world-translucency controls and compare fixed pane and door regions."""
import json
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
# getpos reports eye position. The second storefront has the opaque door on the left.
VIEWS = {
    'front': ((541, -4683, 60, 0, -90, 0), '855_-5088_580', 1000),
    'angle': ((484, -4683, 60, 0, -59.3, 0), '855_-5088_580', 1000),
    'second': ((1894, -1538, 340, 0, 180, 0), '3734_-707_8', 280),
}
STATES = {'on': 1, 'off': 0, 'return': 1}
ORDER = ('opaque_decals_done', 'translucent_begin', 'translucent_end')
GLASS_ALLOCATION = 'size=256x256 levels=4 format=15'


def inspect(log, run):
    markers = re.findall(r'^GLASS_(\w+)[ \t]*$', log, re.M)
    expected = [view+'_'+state for view in VIEWS for state in STATES]
    if markers != expected + ['END'] or re.findall(r'^Map: (\S+)', log, re.M) != ['c1m3_mall']:
        raise ValueError('Missing or reordered mall camera markers')
    if re.search(r'^Unknown command: |AN ERROR HAS OCCURR?ED|DX11: cannot upload texture|^PBR_(PACK|DDS) ', log, re.M):
        raise ValueError('Scenario, texture upload or stock pack failure')
    aa = {line for line in log.splitlines() if line.startswith('DX11_SMAA ')}
    if aa != {'DX11_SMAA mode=2 size=1280x720 passes=3'}:
        raise ValueError('Expected SMAA Ultra at 1280x720')
    winners = re.findall(r'^VPK_SOURCE file=materials[\\/]glass[\\/]hotel_glass001\.vmt winner="([^"]+)"', log, re.M | re.I)
    if not winners or any(not path.lower().replace('\\', '/').endswith('/left4dead2/pak01_dir.vpk') for path in winners):
        raise ValueError('Expected original hotel_glass001 VMT')
    allocations = sorted(set(re.findall(r'^DX11_TEXTURE name=glass/hotel_glass001 (.+)$', log, re.M)))
    if allocations != [GLASS_ALLOCATION]:
        raise ValueError('Expected exactly one 256x256 four-mip hotel glass allocation')
    frames = {}
    for frame, seq, stage in re.findall(r'^DX11_ORDER frame=(\d+) seq=(\d+) mainRT=1 view=main stage=(\S+)', log, re.M):
        if stage in ORDER:
            frames.setdefault(frame, []).append((int(seq), stage))
    ordered = sum(tuple(stage for _, stage in events) == ORDER and events == sorted(events)
                  for events in frames.values())
    if not ordered:
        raise ValueError('No complete main-view translucency order trace')
    sections = re.split(r'^GLASS_\w+[ \t]*$', log, flags=re.M)[1:-1]
    hits = {}
    for name, section in zip(expected, sections, strict=True):
        view, state = name.split('_')
        values = re.findall(r'^"r_drawtranslucentworld" = "([01])"', section, re.M)
        if values != [str(STATES[state])]:
            raise ValueError('Unexpected world-layer setting: ' + name)
        positions = re.findall(r'^setpos (.+);setang (.+)$', section, re.M)
        if len(positions) != 1:
            raise ValueError('Missing or duplicate getpos: ' + name)
        pose = [float(n) for part in positions[0] for n in part.split()]
        if len(pose) != 6 or not np.allclose(pose, VIEWS[view][0], rtol=0, atol=.05):
            raise ValueError('Camera drift: ' + name)
        written = re.findall(r"^Wrote 'screenshots/([^']+)\.jpg'", section, re.M)
        if written != ['vis_'+run+'_'+name]:
            raise ValueError('Mismatched screenshot: ' + name)
        # mat_crosshair traces BSP lightmapped surfaces, not model visibility.
        hit = re.findall(r'^hit material "([^"]+)"', section, re.M)
        expected_patch = 'maps/c1m3_mall/glass/hotel_glass001_' + VIEWS[view][1]
        if hit != [expected_patch]:
            raise ValueError('Unexpected or missing crosshair material: ' + name)
        hits[name] = hit
    return dict(allocations=allocations, orderedFrames=ordered, crosshair=hits)


def region(images, x):
    # Sample away from the center mullion. Both regions use the same scan lines.
    a, b, c = [image[312:408, x-48:x+48] for image in images]
    def mae(left, right):
        return round(float(np.abs(left-right).mean()), 4)
    return dict(box=[x-48, 312, x+48, 408], meanRGB=[np.round(t.mean(axis=(0, 1)), 3).tolist() for t in (a, b, c)],
                onOffMAE=mae(a, b), offReturnMAE=mae(b, c), returnDriftMAE=mae(a, c))


def measure(run):
    if not re.fullmatch('[0-9a-f]{10}', run):
        raise ValueError('Expected a ten-digit mall_glass run ID')
    folder = ROOT / 'build/perf' / ('mall_glass-vis_' + run)
    if (folder/'exit.txt').read_text().strip() != '0':
        raise ValueError('Incomplete capture')
    game = (folder/'game.log').read_text(encoding='utf-8', errors='replace')
    if 'ShaderAPI: connected shaderapidx11.dll' not in game or 'DX11: quality=3 pbr=1 ibl=1 gtao=1 ssgi=1 ssr=1' not in game:
        raise ValueError('Expected DX11 quality 3')
    scenario = (ROOT/'tests/runtime/mall_glass.txt').read_text().replace('jpeg ', 'jpeg vis_'+run+'_')
    if (folder/'scenario.txt').read_text().strip() != scenario.strip():
        raise ValueError('Scenario differs from reviewed camera sequence')
    evidence = inspect((folder/'console.log').read_text(encoding='utf-8', errors='replace'), run)
    views = {}
    for name, (_, probe, door_x) in VIEWS.items():
        images = []
        for state in STATES:
            with Image.open(folder/(name+'_'+state+'.jpg')) as image:
                if image.size != (1280, 720):
                    raise ValueError('Unexpected resolution')
                images.append(np.asarray(image.convert('RGB'), dtype=np.float32))
        if any(image.mean() < 1 or image.std() < 1 for image in images):
            raise ValueError('Empty mall glass frame: ' + name)
        pane, door = region(images, 640), region(images, door_x)
        if min(pane['onOffMAE'], pane['offReturnMAE']) < 1 or pane['returnDriftMAE'] > 2:
            raise ValueError('Glass pane did not change and recover: ' + name)
        if max(door[k] for k in ('onOffMAE', 'offReturnMAE', 'returnDriftMAE')) > 2:
            raise ValueError('Opaque control drifted: ' + name)
        views[name] = dict(expectedPatch='maps/c1m3_mall/glass/hotel_glass001_'+probe,
                           pane=pane, door=door)
    return dict(run=run, **evidence, views=views)


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('Usage: python scripts/measure-mall-glass.py run-id')
    print(json.dumps(measure(sys.argv[1]), indent=2))
