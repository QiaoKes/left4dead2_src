"""Summarize Tracy CSV exports by client probe phase, inclusive wall time."""
import argparse
from collections import defaultdict
import csv
import json
from math import ceil
from pathlib import Path


def simulation(rows):
    # Frames and simulation steps are not 1:1. Associate only nested zones
    # on the tick's own thread. Events on workers are not CPU time on it.
    ticks = []
    calls = defaultdict(int)
    for thread in rows.values():
        current = None
        for start, end, name in sorted(thread, key=lambda x: (x[0], -x[1], x[2] != 'Sim.Tick')):
            if name == 'Sim.Tick':
                current = defaultdict(int)
                ticks.append(current)
                limit = end
            if current is not None and end <= limit and start < limit:
                current[name] += end - start
                calls[name] += 1
    if not ticks:
        return {}
    slow = sorted(ticks, key=lambda t: t['Sim.Tick'], reverse=True)[:ceil(len(ticks) * .01)]
    keys = sorted(set().union(*ticks))
    def average(group):
        return {k: round(sum(t.get(k, 0) for t in group) / len(group) / 1e6, 5) for k in keys}
    means = average(ticks)
    return dict(ticks=len(ticks), inclusiveMsPerTick=means, calls=dict(calls),
                inclusiveNsPerCall={k: round(sum(t.get(k, 0) for t in ticks) / calls[k], 2) for k in keys},
                slowTickCount=len(slow),
                slowTickInclusiveMs=average(slow))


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
    sim = {key: defaultdict(list) for key in phases}
    with (folder / 'zones.csv').open(encoding='utf-8-sig') as f:
        for row in csv.DictReader(f):
            start = int(row['ns_since_start'])
            end = start + int(row['exec_time_ns'])
            for key, (lo, hi) in phases.items():
                if lo <= start and end <= hi:
                    sums[key][row['name']] += end - start
                    frames[key] += row['name'] == 'Host.Frame'
                    if row['name'].startswith('Sim.'):
                        sim[key][row['thread']].append((start, end, row['name']))
    if not all(frames[k] for k in phases):
        raise ValueError('missing complete Host.Frame zones')
    return {k: dict(frames=frames[k], **simulation(sim[k]), inclusiveMsPerFrame={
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
