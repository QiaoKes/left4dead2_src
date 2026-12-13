"""Check same-build common infected poses and burning across three isolated runs."""
import csv
from pathlib import Path
import re
import sys

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / 'tests/runtime/animation.txt').read_text(encoding='ascii').strip()
NAMES = re.findall(r'^jpeg (\w+) 97$', SOURCE, re.M)


def samples(log):
    frames = re.findall(r'^ANIMATION_SAMPLE frame=(\d+) time=([\d.]+) entity=(\d+) sequence=(\d+) '
                        r'cycle=([\d.]+) origin=([\d.,-]+) wound=0 burning=([01])\s*$', log, re.M)
    if ([int(f[0]) for f in frames] != list(range(17)) or len({f[2] for f in frames}) != 1 or
            [int(f[6]) for f in frames] != [0]*8 + [1]*9 or
            any(float(a[1]) > float(b[1]) for a, b in zip(frames, frames[1:]))):
        raise ValueError('Missing, reordered, replaced or incorrectly burning subject')
    burn = frames[8:16]
    if len({f[5] for f in burn}) < 2 or len({(f[3], f[4]) for f in burn}) < 2:
        raise ValueError('No movement during particle-free burn')
    return frames


def capture(suffix, mode):
    if not re.fullmatch('[0-9a-f]{10}', suffix):
        raise ValueError('Expected infected capture suffix')
    tag = 'infected_' + suffix
    folder = ROOT / 'build/perf' / tag

    def read(name):
        return (folder / name).read_text(encoding='utf-8-sig', errors='replace')

    args = read('args.txt')
    log = read('console.log')
    backend = 'shaderapidx9.dll' if mode == 'dx9' else 'shaderapidx11.dll'
    quality = 3 if mode == 'ultra' else 0
    if (read('scenario.txt').replace('jpeg '+tag+'_', 'jpeg ').strip() != SOURCE or
            f'-testscript {tag}.txt ' not in args or f'-dx11quality {quality} ' not in args or
            '-localbaseline ' not in args or ('-shaderapi ' in args) != (mode == 'dx9') or
            'ShaderAPI: connected '+backend not in read('game.log') or read('exit.txt').strip() != '0' or
            'ANIMATION_CAPTURE_END' not in log or re.search(
                r'ANIMATION_SUBJECT_MISSING|AN ERROR HAS OCCURRED|^Unknown command: |DX11: cannot upload texture', log, re.M)):
        raise ValueError('Unexpected scenario, launch options or client failure')
    camera = re.findall(r'^setpos (.+);setang (.+)$', log, re.M)
    if len(camera) != 1:
        raise ValueError('Missing or duplicate camera')
    values = list(map(float, ' '.join(camera[0]).split()))
    target = [2270.051514, 5111.726562, 510.03125, 9, 0, 0]
    if len(values) != 6 or any(abs(x-y) > .01 for x, y in zip(values, target)):
        raise ValueError('Changed camera')
    if mode != 'dx9' and not all(marker in log for marker in (
            'DX11: first Infected palette ', 'DX11: first instance wound cutout ',
            'DX11: first infected burn, skinned=1')):
        raise ValueError('Missing DX11 infected rendering path')
    expected = {'ultra': {'DX11_SMAA mode=2 size=1280x720 passes=3'},
                'off': {'DX11_SMAA mode=0 size=1280x720 passes=0'}, 'dx9': set()}
    if set(re.findall(r'^DX11_SMAA .+$', log, re.M)) != expected[mode]:
        raise ValueError('Unexpected SMAA')
    frames = samples(log)
    for name in NAMES:
        with Image.open(folder / (name+'.jpg')) as image:
            image.load()
            if image.size != (1280, 720) or image.mode != 'RGB':
                raise ValueError('Unexpected image layout')
    hashes = {Path(row['Path']).name: row['Hash'] for row in csv.DictReader(read('hashes.csv').splitlines())}
    if len(hashes) != 8 or not all(re.fullmatch('[a-fA-F0-9]{64}', h) for h in hashes.values()):
        raise ValueError('Incomplete module evidence')
    print(mode, tag, 'entity', frames[0][2], 'burn sequence/cycle', [f[3:5] for f in frames[8:]])
    return hashes


if __name__ == '__main__':
    if len(sys.argv) != 4:
        raise SystemExit('Supply ultra, off and dx9 capture suffixes in that order')
    builds = [capture(s, m) for s, m in zip(sys.argv[1:], ('ultra', 'off', 'dx9'))]
    if any(b != builds[0] for b in builds):
        raise ValueError('Different staged modules or VScript')
