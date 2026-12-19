"""Replay an isolated interactive capture. All times in ms unless suffixed QPC or ns."""

import argparse
from array import array
from bisect import bisect_right
from collections import Counter, defaultdict, deque
import csv
from heapq import heappush, heappushpop
from html import escape
import json
import math
from pathlib import Path
from statistics import fmean
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from perf_session import FIELD, scalar
from play_policy import SPIKE, SLOW, SUSTAINED, BEFORE, AFTER

GPU = 'world models decals shadow flashlight water translucent particles viewmodel post ui resolve other staticprops reflection bloom composite'.split()
HOST = 'sim client render wait cldll input sound'.split()
STAGES = (
    [s + '_ms' for s in HOST]
    + [
        'unexplained_ms',
        'batch_ms',
        'bind_ms',
        'submit_ms',
        'sync_ms',
        'sim_director_ms',
        'sim_infected_ms',
        'sim_physics_ms',
        'sim_bot_ms',
        'client_bone_ms',
        'client_anim_ms',
        'client_model_ms',
        'gpu_frame_ms',
        'pm_gpu_ms',
        'pm_cpu_ms',
        'pm_present_ms',
    ]
    + ['gpu_' + k + '_ms' for k in GPU]
)
FIELDS = (
    (
        'frame tick tid begin end map state focus active menu paused loading infected infected_tick attackers combat flashlight view '
        'threaded queue x y z pitch yaw frame_ms render_frame render_tid present_qpc present_ms '
        'gpu_status draws triangles'
    ).split()
    + STAGES
    + [s + k for s in GPU for k in ('_draws', '_triangles')]
)


def stats(samples, *, present=False):
    if not samples:
        return {'count': 0}
    a = sorted(samples)
    n = len(a)
    values = dict(
        count=n,
        p99_ms=round(a[math.ceil(n * 0.99) - 1], 4),
        mean_ms=round(fmean(a), 4),
        over16=sum(x >= SPIKE for x in a),
        over33=sum(x >= 2 * SPIKE for x in a),
    )
    if present:
        values['average_fps'] = round(1000 / fmean(a), 2)
        values['low1_fps'] = round(1000 / fmean(a[-math.ceil(n / 100) :]), 2)
    return values


def state(row):
    for key, value, label in [
        ('focus', 0, 'background'),
        ('loading', 1, 'loading'),
        ('menu', 1, 'menu'),
        ('paused', 1, 'paused'),
        ('active', 0, 'inactive'),
    ]:
        if row.get(key) == value:
            return label
        if row.get(key) != 1 - value:
            return 'unknown'
    return 'play'


def present_rows(path, pid, issues):
    if not path.exists():
        return
    with path.open(encoding='utf-8-sig', newline='') as f:
        reader = csv.DictReader(f)
        if not {'TimeInQPC', 'ProcessID', 'MsBetweenPresents', 'SwapChainAddress'} <= set(
            reader.fieldnames or []
        ):
            issues['invalid_present_header'] += 1
            return
        last = 0
        for r in reader:
            try:
                if int(r['ProcessID']) != pid:
                    issues['foreign_pid'] += 1
                    continue
                qpc = int(r['TimeInQPC'])
                if qpc <= last:
                    issues['unordered_present'] += 1
                    continue
                last = qpc
                out = dict(present_qpc=qpc, chain=r['SwapChainAddress'])
                for key, source in [
                    ('present_ms', 'MsBetweenPresents'),
                    ('pm_cpu_ms', 'MsCPUBusy'),
                    ('pm_gpu_ms', 'MsGPUBusy'),
                    ('pm_present_ms', 'MsInPresentAPI'),
                ]:
                    if r.get(source) not in (None, '', 'NA'):
                        value = float(r[source])
                        if math.isfinite(value) and value >= 0:
                            out[key] = value
                        else:
                            issues['invalid_present_metric'] += 1
                yield out
            except (ValueError, TypeError):
                issues['invalid_present_row'] += 1


def joined(folder, report):
    # The producer host frame can finish before or after the render thread. Drain
    # in host order with a bounded backlog, never join by coincident frame numbers.
    issues, counts = report['issues'], report['events']
    hosts, draws, render, work = deque(), {}, {}, deque()
    previous = None
    with (folder / 'events.log').open(encoding='utf-8-sig', errors='replace') as log:
        header = log.readline()
        session = {k: scalar(v) for k, v in FIELD.findall(header)}
        if (
            not header.startswith('PERF_SESSION ')
            or session.get('version') != 1
            or session.get('pid', 0) <= 0
            or session.get('frequency', 0) <= 0
        ):
            raise ValueError('invalid event session')
        for k in ('pid', 'frequency'):
            if report['run'].get(k, session[k]) != session[k]:
                raise ValueError('run and trace disagree on ' + k)
        report['session'] = session
        pm = present_rows(folder / 'frames.csv', session['pid'], issues)
        point = next(pm, None)

        def drain():
            nonlocal previous
            h = hosts.popleft()
            h['state'] = state(h)
            while work and work[0][0] <= h['end']:
                q, kind, r = work.popleft()
                if q >= h['begin']:
                    for k, v in r.items():
                        key = kind.lower() + '_' + k
                        if key in STAGES:
                            h[key] = h.get(key, 0) + v
            independent = [k + '_ms' for k in HOST if k != 'sim' or h.get('threaded') == 0]
            if all(k in h and h[k] >= 0 for k in independent):
                residual = h['frame_ms'] - sum(h[k] for k in independent)
                if residual >= -0.001:
                    h['unexplained_ms'] = round(max(0.0, residual), 5)
                else:
                    issues['overlapping_host_timers'] += 1
            d = draws.pop(h['frame'], None)
            if d:
                frame = d['frame']
                h.update(render_frame=frame, render_tid=d['tid'])
                h.update((k, v) for k, v in d.items() if k in STAGES or k == 'present_qpc')
                # The interval preceding the first presentation after a menu,
                # focus switch or gap is not comparable to continuous gameplay.
                if (
                    previous
                    and previous['state'] == h['state']
                    and previous.get('map') == h.get('map')
                    and previous.get('chain') == d.get('chain')
                    and previous['frame'] + 1 == frame
                    and d.get('present_ms', 0) > 0
                    and 'present_qpc' in previous
                ):
                    h['present_ms'] = d['present_ms']
                previous = dict(d, state=h['state'], map=h.get('map'))
                records = render.pop(frame, {})
                gpu = records.get('GPU', {})
                h['gpu_status'] = gpu.get('status', 'missing')
                if h['gpu_status'] == 'ok' and gpu.get('frame_ms', -1) >= 0:
                    h.update(('gpu_' + k, v) for k, v in gpu.items() if 'gpu_' + k in STAGES)
                elif h['gpu_status'] == 'ok':
                    h['gpu_status'] = 'invalid'
                stage = records.get('STAGE', {})
                if stage and stage.get('qpc') == d.get('qpc'):
                    for suffix in ('draws', 'triangles'):
                        values = {
                            k.replace('postcomposite_', 'composite_'): v
                            for k, v in stage.items()
                            if k.endswith('_' + suffix)
                        }
                        if values:
                            h[suffix] = sum(values.values())
                            h.update(values)
                else:
                    issues['missing_or_mismatched_stage'] += 1
            else:
                previous = None
                h['gpu_status'] = 'unlinked'
            return h

        footer = None
        total = 0
        last_host = -1
        for line in log:
            tag, _, body = line.partition(' ')
            if tag == 'PERF_END_SESSION':
                footer = {k: scalar(v) for k, v in FIELD.findall(body)}
                if log.read(1):
                    raise ValueError('multiple sessions in events.log')
                break
            total += 1
            counts[tag] += 1
            if tag not in (
                'PERF_PLAY',
                'PERF_PLAY_MODE',
                'PERF_DRAW',
                'PERF_STAGE',
                'PERF_GPU',
                'PERF_SIM',
                'PERF_CLIENT',
            ):
                continue
            r = {k: v if k in ('map', 'status') else scalar(v) for k, v in FIELD.findall(body)}
            if not r.get('tid') or not r.get('event_qpc'):
                issues['invalid_event'] += 1
                continue
            if tag == 'PERF_PLAY_MODE':
                report['mode'] = r
            elif tag == 'PERF_PLAY':
                if r['frame'] <= last_host or r['end'] <= r['begin'] or r['frame_ms'] <= 0:
                    raise ValueError('invalid PLAY frame or clock')
                last_host = r['frame']
                hosts.append(r)
                if len(hosts) > 128:
                    yield drain()
            elif tag in ('PERF_SIM', 'PERF_CLIENT'):
                work.append((r['event_qpc'], tag[5:], r))
                if len(work) > 8192:
                    work.popleft()
                    issues['work_backlog'] += 1
            elif tag == 'PERF_DRAW':
                lo, hi = r.get('begin_qpc', 0), r.get('end_qpc', 0)
                while point and point['present_qpc'] < lo:
                    issues['unmatched_present'] += 1
                    point = next(pm, None)
                matches = []
                while point and point['present_qpc'] <= hi:
                    matches.append(point)
                    point = next(pm, None)
                if len(matches) == 1:
                    r.update(matches[0])
                else:
                    issues['ambiguous_present' if matches else 'missing_present'] += 1
                host = r['host_frame']
                if host < 0:
                    issues['missing_host_marker'] += 1
                elif host in draws:
                    issues['duplicate_host_marker'] += 1
                    draws[host] = None
                else:
                    draws[host] = r
            else:
                item = render.setdefault(r['frame'], {})
                if tag[5:] in item:
                    raise ValueError('duplicate render event')
                item[tag[5:]] = r
            for index in (render, draws):
                if len(index) > 512:
                    del index[next(iter(index))]
                    issues['orphan_render'] += 1
        while hosts:
            yield drain()
        if point:
            issues['unmatched_present'] += 1 + sum(1 for _ in pm)
        if render or draws:
            issues['orphan_render'] += len(render) + len(draws)
        report['footer'] = footer
        if not footer or footer.get('written') != total:
            issues['incomplete_stream'] += 1
        if footer and footer.get('dropped'):
            issues['dropped_events'] += footer['dropped']


def cohort(row):
    # Comparing within broad workload buckets gives context, not an A/B test.
    if (
        row.get('infected', -1) < 0
        or row.get('queue', -1) < 0
        or row.get('flashlight') not in (0, 1)
        or row.get('map') in ('-', 'unknown', None)
    ):
        return None
    return (row['map'], row['infected'] // 20, row['queue'], row['flashlight'], row.get('combat', -1))


class Means:
    def __init__(self):
        self.sums = Counter()
        self.n = Counter()

    def add(self, row):
        for k in STAGES:
            if row.get(k, -1) >= 0:
                self.sums[k] += row[k]
                self.n[k] += 1

    def values(self):
        return {k: round(t / self.n[k], 5) for k, t in self.sums.items()}


def summarize(folder, report, anchors):
    states = Counter()
    gpu = Counter()
    linked = Counter()
    timeline = {}
    samples = array('d')
    presents = array('d')
    groups = defaultdict(Means)
    totals = Means()
    segments = defaultdict(lambda: (array('d'), array('d')))
    top = []
    windows = []
    streak = 0
    previous = None
    with (folder / 'play-frames.csv').open('w', encoding='utf-8', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=FIELDS, extrasaction='ignore')
        writer.writeheader()
        for row in joined(folder, report):
            freq = report['session']['frequency']
            begin = report.setdefault('start_qpc', row['begin'])
            report['end_qpc'] = row['end']
            if row['frame'] in anchors:
                anchors[row['frame']][1] = row['end']
            writer.writerow(row)
            states[row['state']] += 1
            if row['state'] != 'play':
                streak = 0
                previous = None
                continue
            ms = row['frame_ms']
            gpu[row['gpu_status']] += 1
            for field in ('render_frame', 'present_qpc', 'gpu_frame_ms', 'draws', 'present_ms'):
                linked[field] += int(field in row)
            samples.append(ms)
            key = (row.get('map', '?'), row.get('flashlight', -1), row.get('combat', -1))
            host_segment, present_segment = segments[key]
            host_segment.append(ms)
            if 'present_ms' in row:
                presents.append(row['present_ms'])
                present_segment.append(row['present_ms'])
            totals.add(row)
            t = (row['end'] - begin) // freq
            bucket = timeline.setdefault(t, [0, 0.0, 0.0, 0.0, 0])
            bucket[0] += 1
            bucket[1] += ms
            bucket[2] = max(ms, bucket[2])
            if 'gpu_frame_ms' in row:
                bucket[3] += row['gpu_frame_ms']
                bucket[4] += 1
            source = 'present_ms' if 'present_ms' in row else 'frame_ms'
            if previous != (row['frame'] - 1, row.get('map'), source):
                streak = 0
            previous = (row['frame'], row.get('map'), source)
            ms = row[source]
            streak = streak + 1 if ms >= SLOW else 0
            group = cohort(row)
            if ms < SLOW and group:
                groups[(source, group)].add(row)
            if ms >= SPIKE or streak >= SUSTAINED:
                lo, hi = max(begin, row['begin'] - BEFORE * freq), row['end'] + AFTER * freq
                if not windows or windows[-1]['end_qpc'] < lo:
                    windows.append(dict(begin_qpc=lo, end_qpc=hi, triggers=1, worst=row['frame'], peak_ms=ms))
                else:
                    win = windows[-1]
                    win['end_qpc'] = hi
                    win['triggers'] += 1
                    if ms > win['peak_ms']:
                        win.update(worst=row['frame'], peak_ms=ms)
            if ms >= SLOW:
                push = heappush if len(top) < 20 else heappushpop
                push(top, (ms, row['frame'], dict(row, source=source)))
    if not states:
        raise ValueError('missing PERF_PLAY. Check the interactive capture flags and binary.')
    for win in windows:
        win['end_qpc'] = min(win['end_qpc'], report['end_qpc'])
    worst = []
    for _, _, row in sorted(top, reverse=True):
        baseline = groups.get((row['source'], cohort(row)))
        deltas = {}
        if baseline:
            for k, v in baseline.values().items():
                if k in row and baseline.n[k] >= 10:
                    deltas[k] = round(row[k] - v, 4)
        worst.append(dict(row, delta_ms=deltas))
    if not samples:
        report['issues']['no_active_play'] += 1
    elif not presents:
        report['issues']['no_matched_intervals'] += 1
    if samples and not gpu.get('ok'):
        report['issues']['no_gpu_timestamps'] += 1
    report.update(
        states=states,
        linked_play=linked,
        gpu_status=gpu,
        host=stats(samples),
        present=stats(presents, present=True),
        timing_ms=totals.values(),
        timing_count=totals.n,
        worst=worst,
        segments=[
            dict(map=m, flashlight=light, combat=c, present=stats(pm, present=True), **stats(host))
            for (m, light, c), (host, pm) in segments.items()
        ],
        timeline=[
            dict(
                second=t,
                frames=n,
                mean_ms=round(s / n, 4),
                max_ms=peak,
                gpu_ms=round(g / gn, 4) if gn else None,
            )
            for t, (n, s, peak, g, gn) in timeline.items()
        ],
        windows=windows,
    )


def tracy_markers(folder):
    marks = {}
    if (folder / 'markers.csv').exists():
        with (folder / 'markers.csv').open(encoding='utf-8-sig', newline='') as f:
            for r in csv.DictReader(f):
                name = r['MessageName']
                if name.startswith('Play.Frame.') and name[11:].isdigit():
                    marks[int(name[11:])] = [int(r['total_ns']), None]
    return marks


def nested(zones, report):
    # Tracy exports grouped by source, not in begin order. Derive self time
    # only from well-nested children on this thread.
    stack = []
    roots = []
    for lo, hi, name, file, line in sorted(zones, key=lambda z: (z[0], -z[1])):
        while stack and lo >= stack[-1]['end_ns']:
            stack.pop()
        node = dict(
            name=name,
            file=file,
            line=line,
            start_ns=lo,
            end_ns=hi,
            inclusive_ns=hi - lo,
            self_ns=hi - lo,
            children=[],
        )
        if stack:
            parent = stack[-1]
            if hi > parent['end_ns'] or (lo == parent['start_ns'] and hi == parent['end_ns']):
                report['issues']['ambiguous_zone'] += 1
                continue
            parent['self_ns'] -= hi - lo
            parent['children'].append(node)
        else:
            roots.append(node)
        stack.append(node)
    return roots


def tracy(folder, report, anchors):
    windows = []
    if not (folder / 'zones.csv').exists():
        return []
    marks = sorted((qpc, ns) for ns, qpc in anchors.values() if qpc is not None)
    freq = report['session']['frequency']
    # Map only the slowest few frames. Never expand the entire Tracy recording
    # into Python objects. A nearby synchronization marker is required.
    for row in report['worst'][:8]:
        if not marks:
            break
        qpc, ns = min(marks, key=lambda m: abs(m[0] - row['end']))
        if abs(qpc - row['end']) > 2 * freq:
            continue
        lo = ns + round((row['begin'] - qpc) * 1e9 / freq)
        hi = ns + round((row['end'] - qpc) * 1e9 / freq)
        windows.append((lo, hi, row['frame']))
    if not windows:
        if report['worst']:
            report['issues']['missing_tracy_sync'] += 1
        return []
    windows.sort()
    starts = [w[0] for w in windows]
    buckets = defaultdict(list)
    with (folder / 'zones.csv').open(encoding='utf-8-sig', newline='') as f:
        for r in csv.DictReader(f):
            x = int(r['ns_since_start'])
            y = x + int(r['exec_time_ns'])
            if y <= x:
                continue
            i = bisect_right(starts, x) - 1
            if i < 0 or windows[i][1] <= x:
                i += 1
            while i < len(windows) and windows[i][0] < y:
                lo, hi, frame = windows[i]
                bucket = buckets[(frame, r['thread'])]
                if len(bucket) < 20000:
                    bucket.append((x, y, r['name'], r.get('src_file', ''), r.get('src_line', '')))
                else:
                    report['issues']['truncated_zones'] += 1
                i += 1
    result = []
    for lo, hi, frame in windows:
        for (n, thread), zones in buckets.items():
            if n == frame:
                result.append(
                    dict(frame=n, thread=thread, begin_ns=lo, end_ns=hi, roots=nested(zones, report))
                )
    if not result:
        report['issues']['no_matching_tracy_zones'] += 1
    return result


def fmt(value):
    if value is None:
        return '—'
    if isinstance(value, float):
        return f'{value:.3f}'
    return escape(str(value))


def table(header, rows):
    body = ['<div class="scroll"><table><tr>' + ''.join(f'<th>{k}</th>' for k in header.split()) + '</tr>']
    for r in rows:
        body.append('<tr>' + ''.join(f'<td>{fmt(cell)}</td>' for cell in r) + '</tr>')
    return ''.join(body) + '</table></div>'


def chart(timeline):
    if not timeline:
        return ''
    width = timeline[-1]['second'] + 1
    peak = max(16.67, max(max(p['mean_ms'], p['gpu_ms'] or 0) for p in timeline))
    parts = ['<svg viewBox="0 0 1000 210" role="img" aria-label="每秒主机工作与 GPU 区间均值">']
    for p in timeline:
        t = p['second']
        parts.append(
            f'<g><title>第 {t} 秒，主机 {fmt(p["mean_ms"])} ms，最长 {fmt(p["max_ms"])} ms，GPU {fmt(p["gpu_ms"])} ms</title>'
        )
        for k, dx, c in (('mean_ms', 0, '#227873'), ('gpu_ms', 0.5, '#d77928')):
            if p[k] is not None:
                h = 180 * p[k] / peak
                parts.append(
                    f'<rect x="{(t + dx) * 1000 / width:.2f}" width="{500 / width:.3f}" y="{180 - h:.2f}" height="{h:.2f}" fill="{c}"/>'
                )
        parts.append('</g>')
    parts.append(f'<text y="205">0 s</text><text x="1000" y="205" text-anchor="end">{width} s</text></svg>')
    return ''.join(parts)


def flame(item):
    bars = []
    hot = defaultdict(lambda: [0, 0, 0])
    lo, hi = item['begin_ns'], item['end_ns']

    def add(z, level):
        x = 1000 * (max(lo, z['start_ns']) - lo) / (hi - lo)
        width = 1000 * (min(hi, z['end_ns']) - max(lo, z['start_ns'])) / (hi - lo)
        name = escape(z['name'])
        ms = z['inclusive_ns'] / 1e6
        location = f'{z["file"]}:{z["line"]}'
        totals = hot[(z['name'], location)]
        totals[0] += z['self_ns'] / 1e6
        totals[1] += ms
        totals[2] += 1
        color = ['#9bd5cc', '#ffce8d', '#94bedb', '#e6b2b0'][level % 4]
        if width > 0.2:
            bars.append(
                f'<g><title>{name} · {ms:.3f} ms · {escape(location)}</title>'
                f'<rect x="{x:.2f}" y="{level * 24}" height="22" width="{width:.2f}" fill="{color}"/>'
            )
            if width > len(z['name']) * 8:
                bars.append(f'<text x="{x + 2:.2f}" y="{level * 24 + 16}">{name}</text>')
            bars.append('</g>')
        return max([level + 1] + [add(c, level + 1) for c in z['children']])

    depth = max(add(z, 0) for z in item['roots'])
    return (
        f'<details><summary>帧 {item["frame"]} · Tracy 线程 {fmt(item["thread"])}</summary>'
        f'<svg viewBox="0 0 1000 {24 * depth}">'
        + ''.join(bars)
        + '</svg>'
        + table(
            '区间 次数 自身毫秒 含子项毫秒 源码',
            ((name, calls, own, total, src)
             for (name, src), (own, total, calls) in sorted(hot.items(), key=lambda pair: -pair[1][0])[:10]),
        )
        + '</details>'
    )


def html(report, folder):
    h = [
        """<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>实玩性能分析</title><style>
body{max-width:1130px;margin:36px auto;padding:0 20px;font:16px/1.65 system-ui,sans-serif;color:#172f3c;background:#f8fafb}
h1,h2{letter-spacing:.03em;margin:1.4em 0 .4em}p{color:#456070}svg{width:100%;font-size:13px}
.scroll{overflow:auto}table{background:#fff;border-collapse:collapse;width:100%;white-space:nowrap;font-variant-numeric:tabular-nums}
td,th{text-align:right;border-bottom:1px solid #dae3ea;padding:7px 10px}th{background:#e7eff2}
td:first-child,th:first-child{text-align:left}summary,a{color:#006761;cursor:pointer}a{margin-right:16px}
details{border-top:1px solid #cfdbdf;padding:8px}tr:hover{background:#e1f3ee}
</style><h1>实玩性能分析</h1>"""
    ]
    for label, file in [
        ('逐帧明细', 'play-frames.csv'),
        ('慢帧窗口', 'slowframes.json'),
        ('汇总', 'summary.json'),
        ('Tracy', 'capture.tracy'),
        ('符号核查', 'symbols.csv'),
        ('运行记录', 'run.json'),
    ]:
        if (folder / file).exists():
            h.append(f'<a href="{file}">{label}</a>')
    h.append(
        f'<p>进程 {report["session"]["pid"]} · 分析模式 {fmt(report["run"].get("mode"))} · 本次诊断不用于正式基准。</p>'
    )
    h.append(
        '<h2>前台游戏</h2><p>实际帧率以连续匹配的 Present 为准。主机工作时长不含完整限帧间隔，不换算成游戏帧率。表中耗时单位均为毫秒。</p>'
    )
    h.append(
        table(
            '口径 样本 FPS 1%低帧 均值 P99 ≥16.67 ≥33.33',
            [
                (
                    label,
                    s['count'],
                    s.get('average_fps') if pm else None,
                    s.get('low1_fps') if pm else None,
                    s.get('mean_ms'),
                    s.get('p99_ms'),
                    s.get('over16'),
                    s.get('over33'),
                )
                for label, s, pm in [
                    ('Present 间隔', report['present'], True),
                    ('主机工作', report['host'], False),
                ]
            ],
        )
    )
    h.append(
        '<p>青色为主机工作，橙色为 GPU 查询区间。按秒取均值，悬停查看峰值。时间轴空白表示没有有效实玩帧。</p>'
        + chart(report['timeline'])
    )
    h.append('<h2>覆盖检查</h2>')
    active = report['host']['count']
    links = report['linked_play']
    h.append(
        f'<p>前台实玩共 {active} 帧，关联渲染提交 {links["render_frame"]} 帧，'
        f'匹配 PresentMon {links["present_qpc"]} 帧，有效 GPU 查询 {links["gpu_frame_ms"]} 帧，'
        f'包含绘制统计 {links["draws"]} 帧。状态切换后的首个 Present 不计入帧间隔。</p>'
    )
    for title, key in [('主机状态', 'states'), ('实玩 GPU 查询', 'gpu_status'), ('全程缺口（含启动、菜单和加载）', 'issues')]:
        h.append(
            f'<p>{title}　'
            + ('　'.join(f'{fmt(k)} × {v}' for k, v in report[key].items()) or '未记录')
            + '</p>'
        )
    h.append(
        '<h2>地图与手电筒</h2><p>按引擎实际状态分组。普通感染者处于攻击状态是战斗的近似指标。视角与负载可能不同，无法据此判定因果。</p>'
    )
    h.append(
        table(
            '地图 灯光 普通感染者攻击 主机帧数 主机均值 主机P99 Present数 FPS 1%低帧',
            [
                (
                    s['map'],
                    {1: '开', 0: '关'}.get(s['flashlight'], '未知'),
                    {1: '有', 0: '无'}.get(s['combat'], '未知'),
                    s['count'],
                    s['mean_ms'],
                    s['p99_ms'],
                    s['present']['count'],
                    s['present'].get('average_fps'),
                    s['present'].get('low1_fps'),
                )
                for s in report['segments']
            ],
        )
    )
    h.append(
        '<h2>慢帧与相近负载</h2><p>优先按 Present 间隔排序，缺失时用主机工作时长。差值取同地图、灯光、队列、攻击状态和感染者数量档（每 20 个一档）下至少 10 个低于 8.33 毫秒样本的均值作参照。只列增加最多的三项，可能嵌套。感染者数量来自服务器定期采样。</p>'
    )
    rows = []
    for r in report['worst']:
        delta = sorted(((v, k) for k, v in r['delta_ms'].items() if v > 0), reverse=True)
        label = '，'.join(f'{k} +{v:.2f}' for v, k in delta[:3]) or ('无上升' if r['delta_ms'] else '无对照')
        rows.append(
            (
                r['frame'],
                r['tick'],
                r['tid'],
                r['map'],
                r['infected'] if r.get('infected', -1) >= 0 else None,
                r.get('present_ms'),
                r['frame_ms'],
                r.get('gpu_frame_ms'),
                r.get('unexplained_ms'),
                label,
            )
        )
    h.append(table('帧 Tick 线程 地图 感染者 Present 主机 GPU 未覆盖 阶段差值', rows))
    h.append(
        '<h2>阶段均值</h2><p>主机未覆盖时间仅扣除互斥区间，异步模拟、线程等待和 GPU 时间不能直接累加。PM 指 PresentMon，CPU Busy 可能包含等待。GPU 查询是区间耗时，与 GPU 忙碌时间含义不同。</p>'
    )
    h.append(
        table(
            '阶段 样本 均值',
            [
                (k, report['timing_count'][k], v)
                for k, v in sorted(report['timing_ms'].items(), key=lambda item: -item[1])
            ],
        )
    )
    h.append('<h2>Tracy 慢帧火焰图</h2>')
    if report['tracy']:
        h.append(
            '<p>通过附近的帧标记近似对齐最慢的 8 帧。条宽表示帧内重叠时长，表格按同一源码位置的完整区间累计自身耗时排序。自身耗时仅扣除可见子区间。源码为计时标记位置，未采集函数采样栈。</p>'
        )
        h.extend(flame(item) for item in report['tracy'])
    else:
        h.append('<p>没有与慢帧匹配的 Tracy 区间，具体函数未知。</p>')
    return ''.join(h) + '</html>'


def review(folder):
    run = (
        json.loads((folder / 'run.json').read_text(encoding='utf-8-sig'))
        if (folder / 'run.json').exists()
        else {}
    )
    issues = Counter()
    report = dict(run=run, issues=issues, events=Counter())
    if run.get('loss'):
        issues['etw_loss'] = run['loss']
    for k in ('memory_evictions', 'disk_drops'):
        if run.get('buffer', {}).get(k):
            issues[k] = run['buffer'][k]
    for k in ('gameExit', 'pmExit', 'tracyExit', 'zonesExit', 'markersExit'):
        if run.get(k):
            issues[k] = run[k]
    marks = tracy_markers(folder)
    summarize(folder, report, marks)
    if 'mode' not in report:
        issues['missing_mode'] += 1
    if run.get('mode') == 'deep':
        if not report.get('mode', {}).get('tracy') or not (folder / 'zones.csv').exists():
            issues['missing_tracy'] += 1
        if not marks:
            issues['missing_markers'] += 1
        if (folder / 'symbols.csv').exists():
            with (folder / 'symbols.csv').open(encoding='utf-8-sig', newline='') as f:
                matches = [r['Matched'].lower() in ('true', '1') for r in csv.DictReader(f)]
            if not matches or not all(matches):
                issues['unmatched_symbols'] += max(1, matches.count(False))
        else:
            issues['missing_symbols'] += 1
    report['tracy'] = tracy(folder, report, marks)
    for name, data in [
        ('summary', report),
        ('slowframes', dict(windows=report['windows'], worst=report['worst'])),
    ]:
        with (folder / (name + '.json')).open('w', encoding='utf-8') as f:
            json.dump(data, f, ensure_ascii=False, allow_nan=False, indent=2)
    (folder / 'review.html').write_text(html(report, folder), encoding='utf-8')
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    args = parser.parse_args()
    result = review(args.folder)
    print('Report:', args.folder / 'review.html')
    print('Present:', result['present'], 'Coverage:', dict(result['issues']))
