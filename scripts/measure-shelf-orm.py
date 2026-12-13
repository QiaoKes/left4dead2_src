"""Measure four BC7 shelf channel controls against both m2-xy and its re-encode."""
import json
import runpy
import subprocess
import sys
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
SHELF = runpy.run_path(str(HERE / 'measure-remix-shelf.py'))
COMPARE = SHELF['COMPARE']
MODES = ('original', 'recode', 'ao', 'roughness', 'metallic')


def compare(runs):
    if len(runs) != len(MODES) or len(set(runs)) != len(MODES):
        raise ValueError('Expected five different captures in order: ' + ', '.join(MODES))
    # Require the same module hashes and measured poses for all five frames.
    rows = list(COMPARE['compare'](runs))
    samples = {}
    for mode, row in zip(MODES, rows):
        run = row['run']
        folder = COMPARE['PERF'] / ('remix_batch-vis_' + run)
        settings = SHELF['settings'](folder, run)
        if mode == 'original':
            expected = settings
        elif settings != expected:
            raise ValueError('Mismatched command or scenario: ' + run)
        log = folder / 'console.log'
        lines = log.read_text(encoding='utf-8', errors='replace').splitlines()
        aa = {line for line in lines if line.startswith('DX11_SMAA ')}
        if aa != {'DX11_SMAA mode=2 size=1280x720 passes=3'}:
            raise ValueError('Unexpected SMAA settings: ' + run)
        checker = 'remix-props.cjs' if mode == 'original' else 'remix-shelf-orm.cjs'
        subprocess.run(['node', HERE / checker, '--replay', mode, log],
                       stdout=subprocess.DEVNULL, check=True)
        with Image.open(folder / 'hotel_shelves.jpg') as image:
            samples[mode] = SHELF['strips'](image)
    return paired(rows, samples)


def paired(rows, samples):
    results = []
    for mode, row in zip(MODES, rows, strict=True):
        # Only the recode-vs-original comparison measures compression drift.
        # Compare every channel substitution to the same recompressed control.
        reference = 'original' if mode in ('original', 'recode') else 'recode'
        strips = SHELF['measure'](samples[mode], samples[reference])
        results.append(dict(mode=mode, reference=reference, **row, strips=strips))
    return results


if __name__ == '__main__':
    if len(sys.argv) != 6:
        raise SystemExit('Usage: python scripts/measure-shelf-orm.py original-id recode-id ao-id roughness-id metallic-id')
    print(json.dumps(compare(sys.argv[1:]), indent=2))
