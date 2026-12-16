"""Split one local client capture on engine QPC markers. No game launch."""
import argparse
import csv
import json
import math
from pathlib import Path
import re
from statistics import mean


def rows(path):
    with path.open(encoding='utf-8-sig', newline='') as source:
        return list(csv.DictReader(source))


def records(text, label):
    return [{k: float(v) for k, v in re.findall(r'(\w+)=([-.\d]+)', line)}
            for line in text.splitlines() if line.startswith(label + ' ')]


def stats(values):
    values = sorted(values)
    if not values:
        raise ValueError('empty phase')
    return dict(mean=mean(values), p50=values[(len(values)-1)//2],
                p99=values[math.ceil(len(values)*.99)-1], peak=values[-1])


def stages(row, frequency):
    keys = ['begin', 'setup', 'view', 'swap', 'finish', 'end']
    marks = [int(row[k+'_qpc']) for k in keys]
    if not marks[0] or marks != sorted(marks):
        return {}
    result = {}
    for i, name in enumerate(['begin', 'setup', 'view', 'swap', 'finish']):
        result[name+'_ms'] = (marks[i+1]-marks[i])*1000/frequency
        lo, hi = (int(row[k+'_cycles']) for k in keys[i:i+2])
        if hi >= lo > 0:
            result[name+'_cycles'] = hi-lo
    return result


def aggregate_dx(dx, start, stop, freq):
    # Slow entries are also part of their 120-Present block. Never add
    # those two series together or include partial blocks at a transition.
    blocks = [v for v in dx if not v['slow'] and
              start <= v['qpc'] - v['interval_ms']*freq/1000 < v['qpc'] < stop]
    count = sum(v['samples'] for v in blocks)
    if not count:
        raise ValueError('no complete DX11 interval')
    keys = [k for k in blocks[0] if k.endswith(('_ms', '_n'))]
    return dict(samples=count, perPresent={k:sum(v[k] for v in blocks)/count for k in keys})


def aggregate_queue(queue, start, stop):
    # The previous complete block ends immediately before this block starts.
    # One-off slow records overlap these blocks and have no independent weight.
    ends = [r for r in queue if not r['slow'] and r['samples'] == 120]
    blocks = [b for a, b in zip(ends, ends[1:])
              if start <= a['qpc'] < b['qpc'] < stop]
    if not blocks:
        return None
    n = len(blocks)*120
    return dict(samples=n, **{k: sum(r[k] for r in blocks)/n
                              for k in ('waits', 'acquires', 'wait_ms', 'handoff_ms')})


def overlap_estimate(data, freq):
    # Optimistic arithmetic bound for a serial host. No scheduling cost,
    # queue backpressure or change of input timing is modeled.
    if any(float(r.get('join_ms', 0)) > 0 for r in data):
        return None
    gaps = []
    for a,b in zip(data,data[1:]):
        if int(b['frame']) != int(a['frame']) + 1:
            continue
        dt = (int(b['qpc']) - int(a['qpc'])) * 1000 / freq
        shorter = min(float(b['server_ms']), float(b['render_ms']))
        if dt > 0:
            gaps.append((dt,max(0,dt-shorter)))
    if not gaps:
        return None
    def rate(values):
        tail = sorted(values,reverse=True)[:math.ceil(len(values)*.01)]
        return dict(meanMs=mean(values),slow1Ms=mean(tail))
    return dict(observed=rate([x for x,_ in gaps]), fullOverlap=rate([y for _,y in gaps]))


def slow_host_segments(data, freq):
    # Host boundaries and Present boundaries differ. Do not sum overlapping jobs.
    intervals = [(int(b['qpc']) - int(a['qpc']), b) for a, b in zip(data, data[1:])
                 if int(b['frame']) == int(a['frame']) + 1 and int(b['qpc']) > int(a['qpc'])]
    if not intervals:
        return None
    slow = sorted(intervals, key=lambda item: -item[0])[:math.ceil(len(intervals) * .01)]
    return dict(count=len(slow), interval_ms=mean(dt for dt, _ in slow)*1000/freq,
                **{key: mean(float(row[key]) for _, row in slow)
                   for key in data[0] if key.endswith('_ms')})


def rate(frames, start, stop):
    gaps = [float(b['msBetweenPresents']) for a, b in zip(frames, frames[1:])
            if start <= int(a['QPCTime']) < int(b['QPCTime']) < stop]
    if not gaps:
        return None
    tail = sorted(gaps, reverse=True)[:math.ceil(.01*len(gaps))]
    return dict(presents=len(gaps), fps=1000/mean(gaps), low1=1000/mean(tail))


def identity(folder):
    run = json.loads((folder/'run.json').read_text(encoding='utf-8-sig'))
    summary = json.loads((folder/'summary.json').read_text(encoding='utf-8-sig'))
    # Only normalize the generated test ID. Keep all workload and camera commands.
    cmd = re.sub(r'perf_[0-9a-f]+\.txt\b', 'perf_ID.txt', run['Command'])
    script = (folder/'perf.txt').read_text(encoding='utf-8-sig')
    script = re.sub(r'(?m)^echo [0-9a-f]+[ _]PERF_', 'echo ID PERF_', script)
    if not summary.get('Poses') or not script.strip():
        raise ValueError('missing camera or scenario')
    route = run.get('CrowdRoute','fixed')
    # End position depends on contacts. Match starting camera and exact replay
    # inputs instead, then show measured movement and combat in both columns.
    return (run['Map'], run['Scene'], run['Seconds'], run['Warmup'], run.get('Crowd', False),
            cmd, script, route, summary['Poses'] if route == 'fixed' else summary['Poses'][:1],
            (folder/'perf_load.nut').read_bytes() if run.get('Crowd') else None)


def route_summary(points, seconds, mode):
    if len(points) != seconds + 1:
        raise ValueError('incomplete route samples')
    distances = []
    for a,b in zip(points,points[1:]):
        if int(b['Tick']) <= int(a['Tick']):
            raise ValueError('route tick did not advance')
        distances.append(math.hypot(float(b['X'])-float(a['X']), float(b['Y'])-float(a['Y'])))
    distance = sum(distances)
    if not math.isfinite(distance) or distance < 64:
        raise ValueError('insufficient player movement')
    shots = int(points[-1]['Shots'])
    if mode == 'combat' and not shots:
        raise ValueError('missing host combat events')
    return dict(DistanceXY=distance, MovingIntervals=sum(d >= 16 for d in distances),
                Intervals=len(distances), Shots=shots, Hits=int(points[-1]['Hits']),
                LightSamples=sum(int(row['Light']) for row in points))


def analyze(folder, baseline=None):
    if baseline is not None and identity(folder) != identity(baseline):
        raise ValueError('baseline camera, scenario or command differs')
    run = json.loads((folder/'run.json').read_text(encoding='utf-8-sig'))
    summary = json.loads((folder/'summary.json').read_text(encoding='utf-8-sig'))
    if not run.get('ClientProbe') or run.get('Failure') or run['GameExit'] or run['LostEvents']:
        raise ValueError('incomplete client probe')
    freq = run['Frequency']
    text = (folder/'console.log').read_text(encoding='utf-8', errors='replace')
    phases = records(text, 'PERF_PHASE')
    if [r['phase'] for r in phases] != [1, 2, 0]:
        raise ValueError('missing or reordered phase markers')
    times = [r['qpc'] for r in phases]
    if not times[0] < times[1] < times[2]:
        raise ValueError('invalid QPC order')
    if abs(times[1]-times[0]-8*freq) > freq or abs(times[2]-times[0]-run['Seconds']*freq) > freq:
        raise ValueError('unexpected phase duration')
    frames = rows(folder/'main-chain.csv')
    host = rows(folder/'host-detail.csv')
    loads = rows(folder/'load.csv')
    dx = records(text, 'PERF_DX11_DETAIL')
    queue = records(text, 'PERF_MAT_QUEUE')
    infected = records(text, 'PERF_INFECTED')
    route = run.get('CrowdRoute','fixed')
    if route not in ('fixed','moving','combat') or summary.get('CrowdRoute','fixed') != route:
        raise ValueError('unknown or inconsistent crowd route')
    if route != 'fixed' and (not summary.get('Route') or not (folder/'route.csv').is_file()):
        raise ValueError('missing route observations')
    motion = route_summary(rows(folder/'route.csv'), run['Seconds']-8, route) if route != 'fixed' else None
    result = dict(diagnostic=True, route=route, focusLosses=summary['LostFocusPolls']+summary['EngineFocusLosses'])
    if result['focusLosses'] or not summary['CameraAligned']:
        raise ValueError('invalid camera or focus')
    for i, phase in enumerate(['before', 'horde']):
        start, stop = times[i:i+2]
        # Keep both endpoints inside the phase, including the trigger frame
        # only if the previous Present is also in that phase.
        window = [b for a,b in zip(frames, frames[1:])
                  if start <= int(a['QPCTime']) < int(b['QPCTime']) < stop]
        gaps = [float(r['msBetweenPresents']) for r in window]
        slow = sorted(gaps, reverse=True)[:math.ceil(len(gaps)*.01)]
        data = [r for r in host if int(r['phase']) == i+1 and start <= int(r['qpc']) < stop]
        if not data or int(data[-1]['qpc']) < stop - freq*.25:
            raise ValueError('missing or truncated host detail')
        spans = [stages(r, freq) for r in data]
        block = dict(seconds=(stop-start)/freq, presents=len(gaps), hostFrames=len(data),
                     fps=1000/mean(gaps), low1=1000/mean(slow), interval=stats(gaps),
                     slowCount=sum(x >= 8 for x in gaps), slowestMs=sum(slow),
                     load=loads[:2] if i==0 else loads[2:],
                     host={k: stats([float(v[k]) for v in data]) for k in data[0] if k.endswith('_ms')},
                     screen={k: stats([s[k] for s in spans if s]) for k in
                             ('begin_ms','setup_ms','view_ms','swap_ms','finish_ms')},
                     present={k:stats([float(v[k]) for v in window]) for k in
                              ('msGPUActive','msInPresentAPI','msUntilRenderComplete')})
        block['hostSlow1'] = slow_host_segments(data, freq)
        block['serialHostEstimate'] = overlap_estimate(data, freq)
        block['dx'] = aggregate_dx(dx, start, stop, freq)
        block['queue'] = aggregate_queue(queue, start, stop)
        block['first4s'] = rate(frames, start, min(stop, start + 4*freq))
        block['crowdFront'] = summary.get('CrowdFront') if i else None
        block['motion'] = motion if i else None
        # The sampled main-view count is printed one frame later.
        counts = [r['opaque_unique'] for r in infected
                  if phases[i]['frame'] <= r['frame'] < phases[i+1]['frame']]
        block['infected'] = dict(samples=len(counts), opaqueUnique=counts,
                                 **stats(counts)) if counts else None
        block['slowHost'] = [dict(seconds=(int(r['qpc'])-start)/freq, frame=int(r['frame']),
                                  **{k:float(v) for k,v in r.items() if k.endswith('_ms')}, **s)
                             for r,s in zip(data,spans) if float(r['render_ms'])+float(r['server_ms']) >= 6]
        block['slowDx'] = [dict(seconds=(r['qpc']-start)/freq, **r) for r in dx
                           if r['slow'] and start <= r['qpc'] < stop]
        block['slowMapPeak'] = max((v['map_ms'] for v in block['slowDx']), default=None)
        block['slowMapOver4'] = sum(v['map_ms'] > 4 for v in block['slowDx'])
        block['slowPresent'] = [dict(seconds=(int(r['QPCTime'])-start)/freq,
                                     gap=float(r['msBetweenPresents']), gpu=float(r['msGPUActive']))
                                for r in window if float(r['msBetweenPresents']) >= 8]
        # Match by overlapping QPC spans. PresentMon timestamps are at
        # Present entry, whereas the DX11 timer ends after Present returns.
        for item in block['slowPresent']:
            end = item['seconds'] * 1000
            def overlap(dxrow):
                other = dxrow['seconds'] * 1000
                return min(end, other) - max(end - item['gap'], other - dxrow['interval_ms'])
            if block['slowDx']:
                match = max(block['slowDx'], key=overlap)
                if overlap(match) >= .5*item['gap']:
                    item.update(dxFrame=match['frame'], overlapMs=overlap(match),
                                mapMs=match['map_ms'], mapCalls=match['map_n'])
        result[phase] = block
    if baseline is not None:
        ref = analyze(baseline)
        result['baseline'] = dict(folder=str(baseline), matched=True)
        for phase in ('before', 'horde'):
            result['baseline'][phase] = {k:v for k,v in ref[phase].items()
                                         if k not in ('slowHost','slowDx','slowPresent')}
    return result


def diagnostic_table(data):
    result = ['<section><h2>分阶段诊断</h2><table><tr><th>指标</th>']
    columns = []
    for phase, label in [('before','触发前'), ('horde','触发后')]:
        if 'baseline' in data:
            columns.append(data['baseline'][phase])
            result.append(f'<th>{label}参考</th>')
        columns.append(data[phase])
        result.append(f'<th>{label}当前</th>')
    result.append('</tr>')
    for label, path in [
        ('平均 FPS','fps'), ('1% Low','low1'), ('前 4 秒 FPS','first4s.fps'),
        ('前 4 秒 1% Low','first4s.low1'), ('前方感染者快照','crowdFront'),
        ('主视图采样数','infected.samples'), ('主视图不透明感染者均值','infected.mean'),
        ('主视图不透明感染者峰值','infected.peak'), ('主机渲染 ms','host.render_ms.mean'),
        ('主视图绘制 ms','screen.view_ms.mean'), ('帧结束 ms','screen.finish_ms.mean'),
        ('主机最慢 1% 帧间隔 ms','hostSlow1.interval_ms'),
        ('主机最慢 1% 服务端 ms','hostSlow1.server_ms'),
        ('主机最慢 1% 渲染 ms','hostSlow1.render_ms'),
        ('主机最慢 1% 汇合等待 ms','hostSlow1.join_ms'),
        ('水平采样路径长度','motion.DistanceXY'), ('水平位移 ≥16 单位的采样段','motion.MovingIntervals'),
        ('总采样段','motion.Intervals'), ('主机玩家开火事件','motion.Shots'),
        ('主机玩家命中事件','motion.Hits'), ('手电开启采样数','motion.LightSamples'),
        ('服务端 ms','host.server_ms.mean'), ('GPU 活跃 ms','present.msGPUActive.mean'),
        ('完整队列样本','queue.samples'), ('队列等待占比','queue.waits'),
        ('队列等待 ms','queue.wait_ms'), ('交接 ms','queue.handoff_ms'),
        ('DX11 完整样本','dx.samples'), ('Map 次数','dx.perPresent.map_n'),
        ('Map ms','dx.perPresent.map_ms'), ('顶点 Map ms','dx.perPresent.vb_ms'),
        ('索引 Map ms','dx.perPresent.ib_ms'), ('常量 Map ms','dx.perPresent.cb_ms'),
        ('顶点 Map 次数','dx.perPresent.vb_n'), ('索引 Map 次数','dx.perPresent.ib_n'),
        ('常量 Map 次数','dx.perPresent.cb_n'),
        ('慢区间 Map 峰值 ms','slowMapPeak'), ('慢区间 Map 超过 4 ms 次数','slowMapOver4'),
        ('Present ms','dx.perPresent.present_ms'),
        ('Present 到渲染完成 ms','present.msUntilRenderComplete.mean'),
        ('Present 到渲染完成 P99 ms','present.msUntilRenderComplete.p99')]:
        result.append(f'<tr><td>{label}</td>')
        for value in columns:
            for key in path.split('.'):
                value = (value or {}).get(key)
            if isinstance(value, list):
                shown = ' / '.join(str(int(x)) for x in value)
            else:
                shown = '—' if value is None else f'{value:.3f}'
            result.append(f'<td>{shown}</td>')
        result.append('</tr>')
    result.append('</table><small>耗时为各自样本均值。队列只计完整 120 帧块，等待占比按 0～1 表示。'
                  '主视图按采样帧去重，前方数量按脚本时刻记录。缺测记为 —。不同线程耗时有重叠。渲染完成时间不含输入到提交或显示器延迟。</small></section>')
    return ''.join(result)


def report(data):
    out = ["""<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<title>DX11 客户端慢帧分析</title><style>
body{font:16px/1.6 system-ui;color:#183042;background:#f4f7fa;max-width:1040px;margin:3% auto;padding:0 1em}
section{background:white;border-radius:12px;padding:20px;margin-bottom:15px}
table{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}
th,td{padding:.45em;text-align:right;border-bottom:1px solid #dee6eb}
th:first-child,td:first-child{text-align:left}h2{margin:0 0 .5em}small{color:#526575}
svg{width:100%;font-size:13px}circle:hover{stroke:black;stroke-width:2}
</style><h1>DX11 客户端慢帧分析</h1>
<p>固定机位 · 本地诊断 · 同一进程 · 已开启额外计时。事件前也可能存在感染者。</p>
<section><table><tr><th>阶段</th><th>活体采样</th><th>平均 FPS</th><th>1% Low</th><th>P99 毫秒</th><th>≥8 毫秒</th><th>最长毫秒</th></tr>"""]
    if data.get('route','fixed') != 'fixed':
        label = '移动战斗' if data['route']=='combat' else '移动尸潮'
        out[0] = out[0].replace('固定机位', label+' · 重放相同输入，接触可能改变实际轨迹')
    phases = [('触发前', data['before']), ('触发后', data['horde'])]
    for name, x in phases:
        alive = ' / '.join(str(int(s['Alive'])) for s in x['load'])
        out.append(f"<tr><td>{name} {x['seconds']:.1f} 秒</td><td>{alive}</td><td>{x['fps']:.1f}</td>"
                   f"<td>{x['low1']:.1f}</td><td>{x['interval']['p99']:.2f}</td>"
                   f"<td>{x['slowCount']}</td><td>{x['interval']['peak']:.2f}</td></tr>")
    out.append('</table></section>' + diagnostic_table(data))
    out.append("""<section><h2>慢帧时间线</h2>
<span style="color:#1457ae">● Present 间隔</span>　<span style="color:#c34615">● DX11 Map 合计</span>
　<small>悬停看时刻和毫秒数。竖虚线为触发时刻。</small>
<svg viewBox="0 0 1000 265">""")
    length = sum(x['seconds'] for _, x in phases)
    peak = max(10, *(v['interval']['peak'] for _, v in phases),
               *(v['map_ms'] for _,x in phases for v in x['slowDx']))
    top = math.ceil(peak/10)*10
    for j in range(6):
        y = 230-j*40
        out.append(f'<path d="M50 {y}H970" stroke="#d7e0e8"/><text x="4" y="{y+5}">{top*j/5:g}</text>')
    for j in range(0, int(length)+1, 2):
        out.append(f'<text x="{45+j*920/length}" y="252">{j}s</text>')
    out.append(f'<path d="M{50+920*phases[0][1]["seconds"]/length} 20V230" stroke="#22384e" stroke-dasharray="4"/>')
    offset = 0
    for _, x in phases:
        for group, key, color in [('slowPresent','gap','#1457ae'), ('slowDx','map_ms','#c34615')]:
            for v in x[group]:
                t = offset+v['seconds']
                out.append(f'<circle fill="{color}" cx="{50+t*920/length}" cy="{230-200*v[key]/top}" r="4">'
                           f'<title>{t:.3f} s · {key} {v[key]:.3f} ms</title></circle>')
        offset += x['seconds']
    out.append("""</svg><p>蓝点只显示 ≥8 ms 的提交间隔。橙点为 DX11 计时区间 ≥8 ms 时的 Map 累计墙钟。两种区间的起止点不同。</p>
</section><section><h2>触发后最长的 10 次提交间隔</h2><table><tr><th>触发后秒</th><th>间隔 ms</th><th>GPU 活跃 ms</th><th>DX11 帧</th><th>重叠 ms</th><th>Map 次数</th><th>Map ms</th></tr>""")
    for v in sorted(data['horde']['slowPresent'], key=lambda x:-x['gap'])[:10]:
        out.append('<tr>'+''.join('<td>'+ (format(v[k], fmt) if k in v else '—')+'</td>'
                   for k,fmt in [('seconds','.3f'),('gap','.2f'),('gpu','.2f'),('dxFrame','.0f'),
                                 ('overlapMs','.2f'),('mapCalls','.0f'),('mapMs','.2f')])+'</tr>')
    out.append("""</table><p>按 QPC 选择时间重叠最多且覆盖至少一半的慢帧。空白表示没有满足条件的匹配。各线程和 GPU 可以同时工作，耗时不能相加。</p></section></html>""")
    return ''.join(out)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--baseline', type=Path)
    args = parser.parse_args()
    result = analyze(args.folder, args.baseline)
    (args.folder/'client-analysis.json').write_text(json.dumps(result, indent=2, allow_nan=False), encoding='utf8')
    (args.folder/'client-analysis.html').write_text(report(result), encoding='utf8')
    for key in ('before', 'horde'):
        r = result[key]
        print(key, 'FPS %.2f low1 %.2f, %d intervals >= 8 ms' % (r['fps'],r['low1'],r['slowCount']))
