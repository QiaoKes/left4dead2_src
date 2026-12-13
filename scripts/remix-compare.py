"""Measure selected 1280x720 hotel regions after checking camera poses and module hashes."""
import json
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image

PERF = Path(__file__).resolve().parents[1] / 'build/perf'
VIEWS = {
    'hotel_props': ((1870, 5448, 2536, 38, -99, 0), {
        'green': (938, 236, 1014, 274), 'blue': (555, 420, 750, 477)}),
    'hotel_shelves': ((2210, 6280, 2728, 17, 90, 0), {'shelf': (681, 386, 747, 423)}),
    'hotel_original_reload': ((1180, 5271, 2728, 45, 90, 0), {
        'ashtray': (1172, 160, 1200, 211), 'carpet': (522, 331, 793, 540)})
}


def metrics(image, roi):
    if image.size != (1280, 720):
        raise ValueError('Expected 1280x720')
    pixels = np.asarray(image.crop(roi).convert('L'), dtype=np.float64)
    return dict(mean=round(float(pixels.mean()), 2),
                horizontalDelta=round(float(np.abs(np.diff(pixels, axis=1)).mean()), 2))


def poses(log, run):
    positions = {}
    pose = None
    for line in log.splitlines():
        if line.startswith('setpos '):
            pose = [float(x) for x in line[7:].replace(';setang ', ' ').split()]
        match = re.match(r"^Wrote 'screenshots/vis_"+re.escape(run)+r"_(\w+)\.jpg'", line)
        if match:
            name = match[1]
            if name in VIEWS:
                if (name in positions or pose is None or len(pose) != 6 or
                        not np.allclose(pose, VIEWS[name][0], rtol=0, atol=.01)):
                    raise ValueError('Duplicate or unsettled pose: '+name)
                positions[name] = pose
            pose = None
    if set(positions) != set(VIEWS):
        raise ValueError('Missing hotel camera')
    return positions


def compare(runs):
    hashes = None
    for run in runs:
        if not re.fullmatch('[a-f0-9]{10}', run):
            raise ValueError('Expected a ten-digit run ID')
        folder = PERF / ('remix_batch-vis_'+run)
        log = (folder/'console.log').read_text(encoding='utf-8', errors='replace')
        if (folder/'exit.txt').read_text().strip() != '0' or 'REMIX_BATCH_END' not in log:
            raise ValueError('Incomplete capture: '+run)
        current = (folder/'hashes.csv').read_bytes()
        if not current or (hashes is not None and hashes != current):
            raise ValueError('Module hashes do not match')
        hashes = current
        result = {'run': run}
        for name in poses(log, run):
            with Image.open(folder/(name+'.jpg')) as image:
                for label, roi in VIEWS[name][1].items():
                    result[label] = metrics(image, roi)
        yield result


if __name__ == '__main__':
    if len(sys.argv) < 3:
        raise SystemExit('Usage: python scripts/remix-compare.py run-id run-id [...]')
    print(json.dumps(list(compare(sys.argv[1:])), indent=2))
