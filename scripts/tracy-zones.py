"""Summarize Tracy CSV exports by client probe phase, inclusive wall time."""
import argparse
from collections import defaultdict
import csv
import json
from pathlib import Path


def summarize(folder):
    with (folder / 'markers.csv').open(encoding='utf-8-sig') as f:
        markers = [(r['MessageName'], int(r['total_ns'])) for r in csv.DictReader(f)
                   if r['MessageName'].startswith('Probe.')]
    if [name for name, _ in markers] != ['Probe.Before', 'Probe.Horde', 'Probe.End']:
        raise ValueError('missing or repeated probe markers')
    a, b, c = (t for _, t in markers)
    if not a < b < b + 4_000_000_000 <= c:
        raise ValueError('invalid probe duration')
    phases = {'before': (a, b), 'first4s': (b, b + 4_000_000_000), 'horde': (b, c)}
    sums = {key: defaultdict(int) for key in phases}
    frames = defaultdict(int)
    with (folder / 'zones.csv').open(encoding='utf-8-sig') as f:
        for row in csv.DictReader(f):
            start = int(row['ns_since_start'])
            end = start + int(row['exec_time_ns'])
            for key, (lo, hi) in phases.items():
                if lo <= start and end <= hi:
                    sums[key][row['name']] += end - start
                    frames[key] += row['name'] == 'Host.Frame'
    if not all(frames[k] for k in phases):
        raise ValueError('missing complete Host.Frame zones')
    return {k: dict(frames=frames[k], inclusiveMsPerFrame={
        name: round(total / frames[k] / 1e6, 5) for name, total in sorted(values.items())
    }) for k, values in sums.items()}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    folder = parser.parse_args().folder
    result = summarize(folder)
    (folder / 'tracy-zones.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    for k, values in result.items():
        print(k, values['frames'], 'frames', values['inclusiveMsPerFrame'])
