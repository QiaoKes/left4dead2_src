"""Read matching fixed hotel robe views. Inputs are archive directories in mode order."""
import csv
import hashlib
import json
from pathlib import Path
import re
import sys

import numpy as np
from PIL import Image

BOXES = {'shoulder': ('shoulder', (637, 365, 703, 447)), 'front': ('middle', (610, 360, 678, 465)),
         'hem': ('hem', (640, 375, 711, 447)), 'sleeve': ('shoulder', (720, 459, 732, 475))}
MODES = {'stock': None, 'enhanced': ('0.355', '0.215'), 'scalar': ('0.355', '0.215'),
         'dielectric': ('0.355', '0.000'), 'cloth': ('0.720', '0.000')}


def inspect(folder, mode, integrated=False):
    def read(name):
        return (folder / name).read_text(encoding='utf-8-sig', errors='replace')

    match = re.fullmatch(mode + r'-(robe_[a-f0-9]{10})', folder.name)
    if not match or read('exit.txt').strip() != '0':
        raise ValueError('Wrong variant or failed run')
    hashes = {}
    for row in csv.DictReader(read('hashes.csv').splitlines()):
        file = Path(row['Path'])
        if hashlib.sha256(file.read_bytes()).hexdigest() != row['Hash'].lower():
            raise ValueError('Changed inputs: ' + file.name)
        hashes[file.name] = row['Hash']
    if set(hashes) != {'runtime.zip', 'materials.kv', 'scenario.txt', 'c1m1_hotel.bsp'}:
        raise ValueError('Incomplete hashes')
    if mode not in ('enhanced', 'stock'):
        controls = list(csv.DictReader(read('control.csv').splitlines()))
        if [Path(r['Path']).name for r in controls] != ['materials.kv', 'report.json']:
            raise ValueError('Missing control pack')
        for row in controls:
            file = folder / 'packs/local' / Path(row['Path']).name
            if file.resolve() != Path(row['Path']) or hashlib.sha256(file.read_bytes()).hexdigest() != row['Hash'].lower():
                raise ValueError('Changed control pack')
    scenario = read('scenario.txt').replace(match[1] + '_', '')
    hashes['scenario.txt'] = scenario
    log = read('console.log')
    if ('ROBE_CAMERA_END' not in log or 'DX11_SMAA mode=2 size=1280x720 passes=3' not in log
            or re.search('AN ERROR HAS OCCURR?ED|^Unknown command: |DX11: cannot upload texture', log, re.M)):
        raise ValueError('Incomplete hotel capture')
    if mode == 'stock':
        if re.search(r'^PBR_(PACK|DDS) ', log, re.M):
            raise ValueError('Stock pack is not empty')
    else:
        rough, metal = MODES['cloth'] if integrated else MODES[mode]
        if f'DX11_PBR draw=models/props_downtown/hanging_robe roughness={rough} metallic={metal} normal=0 orm=0 ibl=1 ' not in log:
            raise ValueError('Wrong robe material')
        if mode != 'enhanced' and (re.search('^PBR_DDS ', log, re.M) or
                set(re.findall(r'^PBR_PACK material=(\S+)', log, re.M)) != {'models/props_downtown/hanging_robe'}):
            raise ValueError('Unexpected control material')
    poses = np.array([list(map(float, s.replace(';setang', '').split()))
                      for s in re.findall(r'^setpos (.+)$', log, re.M)])
    views = re.findall(r'^setpos_exact (.+)\nsetang_exact (.+)$', scenario, re.M)
    expected = np.repeat([list(map(float, (pos+' '+angle).split())) for pos, angle in views], 2, axis=0)
    expected[:, 2] += 62
    if poses.shape != (12, 6) or not np.allclose(poses, expected, atol=.1, rtol=0):
        raise ValueError('Missing viewpoints')
    result = {}
    for name, (view, box) in BOXES.items():
        frames = []
        for repeat in 'ab':
            file = f'{view}_{repeat}.jpg'
            if f"/{match[1]}_{file}'" not in log:
                raise ValueError('Missing screenshot ' + file)
            with Image.open(folder / file) as image:
                if image.size != (1280, 720):
                    raise ValueError('Unexpected resolution')
                frames.append(np.asarray(image.convert('L').crop(box), dtype=np.float32))
        result[name] = dict(mean=round(float(np.mean(frames)), 2), p99=round(float(np.percentile(frames, 99)), 2),
                            repeatError=round(float(np.abs(frames[0] - frames[1]).mean()), 2))
    return result, hashes, poses


def compare(folders):
    if len(folders) not in (len(MODES), len(MODES)+1):
        raise ValueError('Expected stock, enhanced, scalar, dielectric and cloth folders')
    reports = {}
    for mode, folder in zip(MODES, folders):
        reports[mode], hashes, poses = inspect(Path(folder), mode)
        if mode == 'stock':
            reference, cameras = hashes, poses
        elif hashes != reference or not np.allclose(poses, cameras, atol=.1, rtol=0):
            raise ValueError('Different build, scenario or camera')
    if len(folders) > len(MODES):
        folder = Path(folders[-1])
        reports['integrated'], hashes, poses = inspect(folder, 'enhanced', integrated=True)
        if hashes.pop('materials.kv').lower() != 'cbe684087a7e06aed22dcf51876733c605425785237e9c6a51380bc52cecdc30':
            raise ValueError('Unexpected cloth preview')
        if hashes != {k: v for k, v in reference.items() if k != 'materials.kv'} or not np.allclose(poses, cameras, atol=.1, rtol=0):
            raise ValueError('Different integrated build, scenario or camera')
    return reports


if __name__ == '__main__':
    print(json.dumps(compare(sys.argv[1:]), indent=2))
