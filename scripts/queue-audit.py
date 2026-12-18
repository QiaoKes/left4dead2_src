"""Attribute client queue waits on one QPC timeline. No live capture required."""
import argparse
from bisect import bisect_right
import csv
import json
import math
from pathlib import Path
import re
from statistics import mean


def present_intervals(rows, freq):
    # QPCTime is the API entry. Round durations to ticks before adding to
    # absolute timestamps and merge overlapping intervals exactly once.
    starts, ends = [], []
    for row in rows:
        start = int(row['QPCTime'])
        duration = float(row['msInPresentAPI'])
        if duration < 0 or not math.isfinite(duration):
            raise ValueError('invalid Present duration')
        end = start + round(duration * freq / 1000)
        if ends and start <= ends[-1]:
            ends[-1] = max(ends[-1], end)
        else:
            starts.append(start)
            ends.append(end)

    def overlap(left, right):
        if left >= right:
            return 0
        i = bisect_right(ends, left)
        total = 0
        while i < len(starts) and starts[i] < right:
            total += min(ends[i], right) - max(starts[i], left)
            i += 1
        return total
    return overlap


def parse_jobs(text):
    jobs = []
    for line in text.splitlines():
        if not line.startswith('PERF_MAT_JOB '):
            continue
        job = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', line)}
        d, w, r, e, a, j = (job[key + '_qpc'] for key in
                            ('dispatch', 'worker', 'replay', 'end', 'wait', 'joined'))
        # EndFrame joins the previous job before dispatching the next one.
        if not (0 < d <= w <= r <= e <= j and d <= a <= j and job['waited'] in (0, 1)):
            raise ValueError('invalid PERF_MAT_JOB timestamps')
        if jobs and d < jobs[-1]['joined_qpc']:
            raise ValueError('duplicate, out-of-order or overlapping PERF_MAT_JOB')
        jobs.append(job)
    if not jobs:
        raise ValueError('missing PERF_MAT_JOB, old aggregate logs cannot identify per-task waits')
    return jobs


def phase(jobs, times, overlap, freq, start, stop):
    # Use only complete jobs. No partial replay, cycle count or wait is
    # assigned to either side of a phase boundary.
    scale = 1000 / freq
    presents = sum(start <= t < stop for t in times)
    linked = 0
    rows = []
    for job in jobs:
        d, w, r, e, a, j = (job[key + '_qpc'] for key in
                            ('dispatch', 'worker', 'replay', 'end', 'wait', 'joined'))
        if d < start or j > stop:
            continue
        linked += bisect_right(times, e - 1) - bisect_right(times, r - 1)
        if not job['waited']:
            a = j
        # Disjoint parts of [a,j). An overlap does not prove a causal stall.
        replay = max(0, e - max(a, r))
        api = overlap(max(a, r), e)
        rows.append(dict(**job, dispatch_ms=(w-d)*scale, acquire_ms=(r-w)*scale,
                         replay_ms=(e-r)*scale, present_ms=overlap(r, e)*scale,
                         wait_ms=(j-a)*scale, wait_dispatch_ms=max(0, w-a)*scale,
                         wait_acquire_ms=max(0, r-max(a, w))*scale,
                         wait_replay_other_ms=(replay-api)*scale,
                         wait_present_ms=api*scale, wait_after_replay_ms=(j-max(a, e))*scale))
    if not rows or not presents:
        raise ValueError('phase missing complete jobs or Presents')

    def stats(key):
        values = sorted(row[key] for row in rows)
        return dict(mean=mean(values), p99=values[math.ceil(.99*len(rows))-1], peak=values[-1])

    metrics = {k: stats(k) for k in rows[0] if k.endswith('_ms')}
    total_wait = metrics['wait_ms']['mean']
    return dict(jobs=len(rows), presents=presents, presentsInReplay=linked,
                lockJobs=sum(row.get('lock', 0) for row in rows),
                waited=sum(row['waited'] for row in rows),
                presentShareOfWait=metrics['wait_present_ms']['mean']/total_wait if total_wait else None,
                perJob=metrics, slowestWaits=sorted(rows, key=lambda r: -r['wait_ms'])[:5])


def attach_exclusive(jobs, text):
    keys = 'queue external dynamic instances state targets copy studio draw present'.split()
    records = {}
    for line in text.splitlines():
        if not line.startswith('PERF_REPLAY '):
            continue
        data = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', line)}
        data.pop('tid', None)
        data.pop('event_qpc', None)
        key = data.pop('dispatch_qpc')
        if key in records or set(data) != set(keys + ['commands']):
            raise ValueError('duplicate or incomplete PERF_REPLAY')
        records[key] = data
    if not records:
        return
    for job in jobs:
        data = records.pop(job['dispatch_qpc'])
        if sum(data[k] for k in keys) != job['end_qpc'] - job['replay_qpc']:
            raise ValueError('exclusive stages do not cover replay')
        job['exclusive'] = data
    if records:
        raise ValueError('unmatched PERF_REPLAY')


def frame_end(rows, jobs, freq, start, stop):
    # EndFrame joins the preceding render job. Match by join time, not by
    # frame index or dispatch time. Exclude temporary material locks.
    joins = [job for job in jobs if not job.get('lock')]
    times = [job['wait_qpc'] for job in joins]
    samples = []
    previous = 0
    for row in rows:
        f, r, m, e = (int(row[key + '_qpc']) for key in
                      ('finish', 'render_end', 'material_begin', 'end'))
        if not start <= f < stop or e > stop:
            continue
        if not previous <= f <= r <= m <= e:
            raise ValueError('invalid frame end timestamps')
        previous = e
        i = bisect_right(times, m - 1)
        if i >= len(joins) or joins[i]['joined_qpc'] > e or (i+1 < len(times) and times[i+1] < e):
            raise ValueError('expected one EndFrame join per frame')
        job = joins[i]
        wait = job['joined_qpc'] - times[i] if job['waited'] else 0
        samples.append(dict(notify=r-f, cleanup=m-r, materialOther=e-m-wait, wait=wait, total=e-f))
    if not samples:
        raise ValueError('missing frame end samples')
    return dict(frames=len(samples), meanMs={
        k: mean(row[k] for row in samples)*1000/freq for k in samples[0]})


def dispatch_ticks(rows, jobs, times, freq, start, stop):
    """Link the Present to the host that dispatched its job, not the later join."""
    hosts = [r for r in rows if int(r['material_begin_qpc'])]
    begins = [int(r['material_begin_qpc']) for r in hosts]
    if any(a >= b for a, b in zip(begins, begins[1:])):
        raise ValueError('non-monotonic dispatch windows')
    samples = []
    for index, job in enumerate(jobs):
        d = job['dispatch_qpc']
        if not index or job.get('lock') or d < start or job['joined_qpc'] > stop:
            continue
        h = bisect_right(begins, d) - 1
        if h < 1 or d > int(hosts[h]['end_qpc']):
            continue
        i = bisect_right(times, job['replay_qpc'] - 1)
        if not i or i >= len(times) or times[i-1] < start or times[i] > job['end_qpc']:
            continue
        if i+1 < len(times) and times[i+1] <= job['end_qpc']:
            continue
        samples.append(dict(intervalMs=(times[i]-times[i-1])*1000/freq,
                            tick=int(hosts[h]['tick']) != int(hosts[h-1]['tick']),
                            serverMs=float(hosts[h]['server_ms']),
                            replayMs=(job['end_qpc']-job['replay_qpc'])*1000/freq,
                            gapMs=(d-jobs[index-1]['end_qpc'])*1000/freq))

    def summary(group):
        return dict(frames=len(group), ticks=sum(x['tick'] for x in group),
                    **{k: mean(x[k] for x in group) for k in group[0] if k.endswith('Ms')})

    if not samples:
        return None
    samples.sort(key=lambda x: -x['intervalMs'])
    return dict(all=summary(samples), slowest1pct=summary(samples[:math.ceil(len(samples)/100)]))


def analyze(folder):
    run = json.loads((folder/'run.json').read_text(encoding='utf-8-sig'))
    summary = json.loads((folder/'summary.json').read_text(encoding='utf-8-sig'))
    freq = run['Frequency']
    if (not run.get('ClientProbe') or run.get('Failure') or run['GameExit'] or run['LostEvents']
            or freq <= 0 or summary['LostFocusPolls'] or summary['EngineFocusLosses']
            or not summary['CameraAligned']):
        raise ValueError('incomplete or unfocused client probe')
    text = (folder/'events.log').read_text(encoding='utf-8', errors='replace')
    jobs = parse_jobs(text)
    attach_exclusive(jobs, text)
    marks = re.findall(r'^PERF_PHASE phase=(\d+) qpc=(\d+)', text, re.M)
    if [k for k, _ in marks] != ['1', '2', '0']:
        raise ValueError('missing or reordered phase markers')
    a, b, c = (int(t) for _, t in marks)
    if not a < b or b + 4*freq > c:
        raise ValueError('invalid phase duration')
    with (folder/'main-chain.csv').open(encoding='utf-8-sig', newline='') as stream:
        frames = list(csv.DictReader(stream))
    times = [int(row['QPCTime']) for row in frames]
    if any(a >= b for a, b in zip(times, times[1:])):
        raise ValueError('non-monotonic main-chain QPC')
    overlap = present_intervals(frames, freq)
    windows = [('before', a, b), ('horde', b, c), ('first4s', b, b+4*freq)]
    result = {label: phase(jobs, times, overlap, freq, start, stop) for label, start, stop in windows}
    host = folder/'host-detail.csv'
    if host.exists():
        with host.open(encoding='utf-8-sig', newline='') as stream:
            reader = csv.DictReader(stream)
            if 'material_begin_qpc' in (reader.fieldnames or []):
                rows = list(reader)
                for label, start, stop in windows:
                    result[label]['frameEnd'] = frame_end(rows, jobs, freq, start, stop)
                    result[label]['dispatchTicks'] = dispatch_ticks(rows, jobs, times, freq, start, stop)
    draws = [{k: float(v) for k, v in re.findall(r'(\w+)=([\d.]+)', line)}
             for line in text.splitlines() if line.startswith('PERF_DRAW ')]
    for label, start, stop in windows:
        if 'exclusive' in jobs[0]:
            detail = [j['exclusive'] for j in jobs if start <= j['dispatch_qpc'] and j['joined_qpc'] <= stop]
            result[label]['commandsPerJob'] = mean(d['commands'] for d in detail)
            result[label]['exclusiveMsPerJob'] = {
                key: mean(d[key] for d in detail) * 1000 / freq for key in detail[0] if key != 'commands'}
        selected = [d for d in draws if start <= d['qpc'] < stop]
        if selected:
            result[label]['drawSamples'] = len(selected)
            result[label]['perDrawInterval'] = {
                key: mean(d[key] for d in selected) for key in selected[0] if key != 'qpc'}
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    args = parser.parse_args()
    try:
        result = analyze(args.folder)
    except (ValueError, KeyError, OSError) as error:
        parser.error(str(error))
    out = args.folder/'queue-audit.json'
    out.write_text(json.dumps(result, indent=2, allow_nan=False) + '\n', encoding='utf-8')
    for label, segment in result.items():
        print(label, segment['jobs'], 'jobs, Presents inside replay',
              f"{segment['presentsInReplay']}/{segment['presents']}")
        print('  Mean ms per job', ' '.join(f"{k}={v['mean']:.4f}" for k, v in segment['perJob'].items()))
    print(out)
