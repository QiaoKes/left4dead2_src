"""Recheck the 14 quick campaign batches without launching a game."""
from __future__ import annotations

import argparse
import csv
import hashlib
import html
import json
import math
from pathlib import Path, PureWindowsPath
import re
import subprocess

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
METRICS = dict(CpuPercent='进程 CPU %', Busiest3DPercent='最忙 3D 引擎 %',
               WorkingSetMiB='工作集 MiB', PrivateMiB='专用内存 MiB',
               DedicatedMiB='专用显存 MiB', SharedMiB='共享显存 MiB')


def node(*args):
    proc = subprocess.run(['node', ROOT/'scripts/campaign-visual.cjs', *args],
                          capture_output=True, encoding='utf-8', errors='replace')
    if proc.returncode:
        raise ValueError(proc.stderr.strip()[:600] or 'campaign-visual.cjs failed')
    return json.loads(proc.stdout)


def load_samples(folder):
    pid = int((folder/'pid.txt').read_text(encoding='utf-8-sig'))
    prev = 0
    values = {key: [] for key in METRICS}
    with (folder/'load.csv').open(encoding='utf-8-sig', newline='') as f:
        for row in csv.DictReader(f):
            qpc, interval = int(row['Qpc']), float(row['Seconds'])
            if int(row['ProcessId']) != pid or pid <= 0 or qpc <= prev or not 0 < interval < math.inf:
                raise ValueError('采样进程、顺序或间隔错误')
            prev = qpc
            for key in values:
                if row[key] == '' and key in ('Busiest3DPercent', 'DedicatedMiB', 'SharedMiB'):
                    continue
                n = float(row[key])
                if not math.isfinite(n) or n < 0 or (key.endswith('Percent') and n > 100):
                    raise ValueError('采样越界 ' + key)
                values[key].append(n)
    return {key: dict(samples=len(v), peak=max(v, default=None)) for key, v in values.items()}


def present_windows(folder):
    # These are rolling capture windows including loading and v-sync. Never
    # combine window percentiles into a purported session percentile.
    text = (folder/'console.log').read_text(encoding='utf-8', errors='replace')
    pattern = r'^DX11: (\d+) Present intervals p50=([\d.]+) p99=([\d.]+) ms,'
    rows = []
    for count, low, high in re.findall(pattern, text, re.M):
        window = dict(count=int(count), p50_ms=float(low), p99_ms=float(high))
        if window['count'] <= 0 or not 0 <= window['p50_ms'] <= window['p99_ms'] < math.inf:
            raise ValueError('Present 统计窗口无效')
        rows.append(window)
    return rows


def inspect_frame(source, size, thumb):
    with Image.open(source) as im:
        if im.format != 'JPEG' or im.size != size or im.mode != 'RGB':
            raise ValueError(f'{source.name} JPEG 尺寸或格式错误')
        gray = np.asarray(im.convert('L'))
        r, g, b = np.asarray(im).transpose(2, 0, 1)
        black = float(np.mean(gray <= 3))
        white = float(np.mean(gray >= 252))
        magenta = float(np.mean((r >= 180) & (b >= 180) & (g < 75)))
        im.thumbnail((320, 180))
        im.save(thumb, quality=85)
    return dict(source=source.resolve().as_uri(), thumb=thumb.name,
                sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                black=black, white=white, magenta=magenta)


def motion(poses):
    start, end = poses['spawn'], poses['settled']
    distance = math.dist(start[:2], end[:2])
    yaw = abs((end[4]-start[4]+180) % 360-180)
    return dict(distance=distance, yaw=yaw, observed=distance >= 8 and yaw >= 60)


def review(run, out, routes, perf):
    out.mkdir(exist_ok=True, parents=True)
    result = dict(run=run, expected=sum(map(len, routes)), checked=0, campaigns=[], peaks={})
    reference = None
    for index, route in enumerate(routes, 1):
        folder = perf/f'campaign-visual-{run}-c{index}'
        batch = dict(campaign=index, errors=[], warnings=[], maps=[])
        result['campaigns'].append(batch)
        if not folder.exists():
            batch['pending'] = route
            continue
        try:
            if not (folder/'report.json').exists() and (folder/'validation.log').exists():
                details = (folder/'validation.log').read_text(encoding='utf-8-sig', errors='replace')[:800]
                raise ValueError('采集校验失败 ' + details)
            report = json.loads((folder/'report.json').read_text(encoding='utf-8-sig'))
            if report != node('verifyQuick', folder.resolve(), report['id'], str(report['quality']), report['size'], *route):
                raise ValueError('report.json 与原始证据不符')
            with (folder/'hashes.csv').open(encoding='utf-8-sig', newline='') as f:
                modules = {PureWindowsPath(row['Path']).name: row['Hash'].lower() for row in csv.DictReader(f)}
            batch.update(id=report['id'], size=report['size'], modules=modules, quality=report['quality'], devices=report['devices'])
            signature = (modules, report['size'], report['quality'])
            if reference is None:
                reference = signature
            elif reference != signature:
                batch['errors'].append('与首个有效战役的模块哈希、画质或分辨率不一致')
        except (OSError, ValueError, TypeError, KeyError, csv.Error) as exc:
            batch['errors'].append(str(exc))
            continue
        try:
            batch['present'] = present_windows(folder)
            if not batch['present']:
                batch['warnings'].append('无完整 Present 统计窗口')
            batch['load'] = load_samples(folder)
            for key, data in batch['load'].items():
                if data['peak'] is None:
                    batch['errors'].append('缺采样 ' + key)
                else:
                    result['peaks'][key] = max(result['peaks'].get(key, 0), data['peak'])
        except (OSError, ValueError, TypeError, KeyError, csv.Error) as exc:
            batch['errors'].append('性能采样 ' + str(exc))
        for item in report['results']:
            name = item['map']
            move = motion(item['poses'])
            frames = {}
            batch['maps'].append(dict(map=name, motion=move, frames=frames))
            if not move['observed']:
                batch['warnings'].append(name+' 位移或转向不足')
            for key in ('spawn', 'settled'):
                try:
                    frame = inspect_frame(folder/name/(key+'.jpg'), tuple(map(int, report['size'].split('x'))),
                                          out/f'{name}_{key}.jpg')
                    frames[key] = frame
                    if max(frame['black'], frame['white']) >= .999:
                        batch['errors'].append(f'{name} {key} 黑屏或白屏')
                    if frame['magenta'] >= .005:
                        batch['warnings'].append(f'{name} {key} 高饱和洋红区域，复核是否缺材质')
                except (OSError, ValueError, Image.DecompressionBombError) as exc:
                    batch['errors'].append(f'{name} {key} {exc}')
            if len(frames) == 2:
                result['checked'] += 1
                if frames['spawn']['sha256'] == frames['settled']['sha256']:
                    batch['warnings'].append(name+' 首尾图像完全相同')
    result['ok'] = result['checked'] == result['expected'] and not any(b['errors'] for b in result['campaigns'])
    (out/'report.json').write_text(json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False), encoding='utf-8')
    (out/'report.html').write_text(render(result), encoding='utf-8')
    return result


def render(result):
    esc = html.escape

    def peaks(values):
        return ' · '.join(f'{label} {values[key]:.1f}' for key, label in METRICS.items() if values.get(key) is not None)

    status = '证据完整' if result['ok'] else ('发现异常' if any(b['errors'] for b in result['campaigns']) else '部分覆盖')
    parts = ['<!doctype html><html lang="zh-CN"><meta charset="utf-8"><title>3.7 战役抽样</title>',
             '<style>body{max-width:1100px;margin:auto;padding:2em;background:#141b23;color:#eee;font:16px/1.6 sans-serif}'
             'article{display:flex;flex-wrap:wrap;align-items:center;gap:12px;margin:12px 0}article div{width:260px}'
             'img{max-width:100%;display:block}.error{color:#ff9384}.warning{color:#ffd57a}a{color:#89d6ff}</style>',
             f'<h1>{esc(result["run"])} · {status} · 双帧解码 {result["checked"]}/{result["expected"]}</h1>',
             '<p>仅覆盖加载、战役内换图与首尾抽样。左为出生，右为移动转向后，点击查看原图。'
             '洋红占比 ≥ 0.5% 或移动不足为复核提示。峰值包含加载，不用于判定帧率或视觉收益。</p>',
             '<p>'+peaks(result['peaks'])+'</p><a href="report.json">原始指标</a>']
    for batch in result['campaigns']:
        parts.append(f'<h2>战役 {batch["campaign"]}</h2>')
        if batch.get('pending'):
            parts.append('<p>未采集 · '+esc(' / '.join(batch['pending']))+'</p>')
            continue
        if 'quality' in batch:
            preset = '高画质 3/2' if batch['quality'] == 3 else '沿用隔离配置'
            submitted = sum(d['submitted'] for d in batch['devices'])
            parts.append(f'<p>{preset} · 提交 {submitted} 次 · 失败及拒绝均为零</p>')
        parts.append(peaks({k: v['peak'] for k, v in batch.get('load', {}).items()}))
        windows = batch.get('present', [])
        if windows:
            parts.append(f'<p>Present 共 {len(windows)} 个窗口（含加载与垂直同步）')
            for key, label in [('p50_ms','P50'), ('p99_ms','P99')]:
                values = [w[key] for w in windows]
                parts.append(f' · 各窗口 {label} 范围 {min(values):.2f}～{max(values):.2f} ms')
            parts.append('</p>')
        for level in ('errors', 'warnings'):
            parts.extend(f'<pre class="{level[:-1]}">{esc(issue)}</pre>' for issue in batch[level])
        for item in batch['maps']:
            move = item['motion']
            parts.append(f'<article><div>{esc(item["map"])}<br>位移 {move["distance"]:.1f} · 转向 {move["yaw"]:.1f}°</div>')
            for key in ('spawn', 'settled'):
                frame = item['frames'].get(key)
                parts.append(f'<a href="{esc(frame["source"])}"><img src="{esc(frame["thumb"])}" alt="{key}"></a>'
                             if frame else f'<div>{key} 缺图</div>')
            parts.append('</article>')
    return '\n'.join(parts+['</html>'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', required=True)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    if not re.fullmatch('[a-z0-9][a-z0-9-]{0,35}', args.run):
        parser.error('Invalid campaign run ID')
    routes = node('campaigns')
    if len(routes) != 14 or len({m for route in routes for m in route}) != 57:
        parser.error('Expected 14 campaigns and 57 unique maps')
    result = review(args.run, args.out, routes, ROOT/'build/perf')
    print(f'{result["checked"]}/{result["expected"]} maps decoded, ok={result["ok"]}', args.out/'report.html')
    return int(not result['ok'])


if __name__ == '__main__':
    raise SystemExit(main())
