"""Join one isolated process's Present, async GPU, host and resource records."""
import argparse
from collections import Counter, defaultdict
import sys
import json
import math
from pathlib import Path

from statistics import fmean

sys.path.insert(0, str(Path(__file__).resolve().parent))
from perf_session import Ledger, records, save_csv, timeline, quantiles


def parse(lines, pid=None):
    host, renders = [], defaultdict(dict)
    events, ledger, counts = [], Ledger(), Counter()
    for kind, row in records(lines, pid):
        counts[kind] += 1
        if kind == 'CUT_CHECK' and row.get('equal') != 1:
            counts['CUT_MISMATCH'] += 1
        if kind in ('ASSET', 'MAP', 'RESOURCE'):
            ledger.accept(kind, row)
            continue
        if kind not in ('CPU','DRAW','RES','GPU','DX11_DETAIL','API','STAGE'):
            events.append((kind,row))
            continue
        if not isinstance(row.get('frame'), int) or not isinstance(row.get('qpc'), int):
            raise ValueError(f'incomplete {kind} event')
        if kind == 'CPU':
            if row['begin_qpc'] > row['qpc'] or row['frequency'] <= 0:
                raise ValueError('invalid host clock')
            host.append(row)
        else:
            target = renders[row['frame']]
            if kind in target:
                raise ValueError(f'duplicate {kind} for Present {row["frame"]}')
            target[kind] = row
    return sorted(host, key=lambda x: x['begin_qpc']), renders, events, ledger, counts


def join(host, renders, begin, end):
    # A queued host marker survives multi-threaded material replay. Never
    # assign the CPU frame executing concurrently with an older submission.
    by_id = {r['frame']: r for r in host}
    if len(by_id) != len(host):
        raise ValueError('duplicate host frame')
    rows = []
    for frame, events in sorted(renders.items()):
        dx = events.get('DX11_DETAIL')
        if not dx or not begin <= dx['qpc'] < end:
            continue
        qpc = dx['qpc']
        if rows and rows[-1]['qpc'] >= qpc:
            raise ValueError('non-monotonic Present timestamps')
        row = dict(dx)
        producer = by_id.get(events.get('DRAW', {}).get('host_frame'))
        if producer:
            row.update(('cpu_' + k, v) for k, v in producer.items())
        for name in ('DRAW', 'RES', 'GPU', 'API', 'STAGE'):
            item = events.get(name, {})
            if name != 'GPU' and item and item['qpc'] != qpc:
                raise ValueError(f'{name} timestamp mismatch')
            row.update((name.lower() + '_' + k, v) for k, v in item.items() if k != 'frame')
        row.setdefault('gpu_status', 'missing')
        rows.append(row)
    return rows


def analyze(lines, out, begin=0, end=2**63, threshold=1000/120, radius=5, pid=None):
    if not math.isfinite(threshold) or threshold <= 0 or radius < 0 or end <= begin:
        raise ValueError('invalid trace window')
    host, renders, events, ledger, counts = parse(lines, pid)
    phases = [dict(r, begin_qpc=r['screen_begin_qpc']) for r in host if r.get('phase')]
    if phases:
        save_csv(out/'host-detail.csv', phases)
    for key in ('SIM', 'CLIENT', 'VM', 'INFECTED', 'MAT_QUEUE', 'FAULT'):
        if counts[key]:
            save_csv(out/(key.lower()+'.csv'), [r for kind,r in events if kind == key])
    threads = timeline(host, events, out)
    rows = join(host, renders, begin, end)
    cpu = [r for r in host if begin <= r['begin_qpc'] <= r['qpc'] < end]
    if not cpu:
        raise ValueError('no complete CPU frames')
    save_csv(out/'cpu.csv', cpu)
    report = dict(CpuSamples=len(cpu), Presents=len(rows), SlowThresholdMs=threshold,
                  CpuLinked=sum('cpu_frame' in r for r in rows),
                  MissingDraw=sum('draw_qpc' not in r for r in rows),
                  MissingResources=sum('res_qpc' not in r for r in rows),
                  GpuStatus=Counter(r['gpu_status'] for r in rows))
    report.update(Events=counts, ResourceLedger=ledger.write(out), Threads=threads,
                  MissingApi=sum('api_qpc' not in r for r in rows),
                  MissingStages=sum('stage_qpc' not in r for r in rows))
    for key in cpu[0]:
        if key.endswith('_ms') and all(key in r for r in cpu):
            report[key] = fmean(r[key] for r in cpu)
    valid = [r for r in rows if r['gpu_status'] == 'ok']
    report['GpuSamples'] = len(valid)
    if valid:
        for key in valid[0]:
            if key.startswith('gpu_') and key.endswith('_ms'):
                report[key[4:]] = fmean(r[key] for r in valid)
    # Keep context once even when an entire cluster exceeds the threshold.
    context = set()
    slow = []
    for i, row in enumerate(rows):
        row['slow'] = int(i > 0 and row['interval_ms'] >= threshold)
        if row['slow']:
            slow.append(row['frame'])
            context.update(range(max(0, i-radius), min(len(rows), i+radius+1)))
    report['SlowFrames'] = len(slow)
    report['Timing'] = quantiles(rows)
    for i in context:
        row = rows[i]
        if row['slow']:
            timings = {k:v for k,v in row.items() if k.endswith('_ms') and
                       k not in ('interval_ms','gpu_frame_ms') and v > 0}
            row['largest_intervals'] = ','.join(sorted(timings,key=timings.get,reverse=True)[:3])
    if rows:
        save_csv(out/'trace-frames.csv', rows)
    (out/'slowframes.json').write_text(json.dumps(dict(threshold_ms=threshold, frames=slow,
        context=[rows[i] for i in sorted(context)]), allow_nan=False), encoding='utf-8')
    (out/'trace.json').write_text(json.dumps(report, indent=2, allow_nan=False), encoding='utf-8')
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--pid', type=int)
    parser.add_argument('--begin', type=int, default=0)
    parser.add_argument('--end', type=int, default=2**63)
    parser.add_argument('--slow-ms', type=float, default=1000/120)
    parser.add_argument('--radius', type=int, default=5)
    args = parser.parse_args()
    args.output.mkdir(exist_ok=True, parents=True)
    with args.log.open(encoding='utf-8', errors='replace') as stream:
        analyze(stream, args.output, args.begin, args.end, args.slow_ms, args.radius, args.pid)
