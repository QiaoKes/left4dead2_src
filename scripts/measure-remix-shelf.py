"""Compare matched m2-xy hotel shelf captures. Report evidence, never auto-approve a material."""
import json
import re
import runpy
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
COMPARE = runpy.run_path(str(HERE / 'remix-compare.py'))
MODES = ('original', 'shelf-no-normal', 'shelf-no-orm')


def strips(image):
    """Same 120 texels per strip as remix-prop-audit.py, retaining individual samples."""
    if image.size != (1280, 720):
        raise ValueError('Expected 1280x720 hotel_shelves')
    gray = np.asarray(image.convert('L'), dtype=np.float64)
    y = np.arange(394, 414)[:, None]
    x = 722 - 2 * (y - 400) + np.arange(6)
    return gray[y, x], gray[y, x - 24]


def measure(current, baseline):
    dark, left = current
    before_dark, before_left = baseline
    gap = left - dark
    delta = gap - (before_left - before_dark)
    avg = lambda samples: round(float(samples.mean()), 3)
    return dict(dark=avg(dark), left=avg(left), leftMinusDark=avg(gap),
                gapChange=avg(delta), darkMAE=avg(abs(dark - before_dark)),
                leftMAE=avg(abs(left - before_left)),
                darkerRows=int(np.count_nonzero(gap.mean(axis=1) > 0)))


def settings(folder, run):
    args = (folder / 'args.txt').read_text(encoding='utf-8-sig').strip()
    args, count = re.subn(r'-pbrpackroot "[^"]+"', '-pbrpackroot PACK', args)
    if count != 1 or '-dx11quality 3 ' not in args or '-nomouse' not in args:
        raise ValueError('Expected a single DX11 quality 3 hotel pack and fixed mouse')
    scenario = (folder / 'scenario.txt').read_text(encoding='utf-8-sig')
    if 'mat_force_tonemap_scale 1' not in scenario.splitlines():
        raise ValueError('Expected fixed exposure')
    return tuple(s.replace('vis_' + run, 'vis_ID') for s in (args, scenario))


def compare(runs):
    if len(runs) != 3 or len(set(runs)) != 3:
        raise ValueError('Expected distinct original, shelf-no-normal and shelf-no-orm IDs')
    # Existing comparison verifies run IDs, module hashes, exit, end marker and
    # the actual getpos immediately associated with each measured screenshot.
    rows = list(COMPARE['compare'](runs))
    captures = []
    for mode, row in zip(MODES, rows):
        run = row['run']
        folder = COMPARE['PERF'] / ('remix_batch-vis_' + run)
        options = settings(folder, run)
        log = folder / 'console.log'
        lines = log.read_text(encoding='utf-8', errors='replace').splitlines()
        aa = {line for line in lines if line.startswith('DX11_SMAA ')}
        if aa != {'DX11_SMAA mode=2 size=1280x720 passes=3'}:
            raise ValueError('Unexpected SMAA settings: ' + run)
        subprocess.run(['node', HERE / 'remix-props.cjs', '--replay', mode, log],
                       stdout=subprocess.DEVNULL, check=True)
        with Image.open(folder / 'hotel_shelves.jpg') as image:
            samples = strips(image)
        if mode == 'original':
            baseline, expected = samples, options
        elif options != expected:
            raise ValueError('Mismatched command or scenario: ' + run)
        captures.append(dict(mode=mode, **row, strips=measure(samples, baseline)))
    return captures


if __name__ == '__main__':
    if len(sys.argv) != 4:
        raise SystemExit('Usage: python scripts/measure-remix-shelf.py original-id no-normal-id no-orm-id')
    print(json.dumps(compare(sys.argv[1:]), indent=2))
