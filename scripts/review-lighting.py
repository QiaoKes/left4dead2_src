"""Review real DX11 JPEG captures. Differences have no preferred direction."""
from __future__ import annotations

import argparse
from hashlib import sha256
from html import escape
from io import BytesIO
import json
from pathlib import Path
import re
import tempfile

import numpy as np
from PIL import Image

if __name__ == '__main__':
    from lab_quality import compare
else:
    from scripts.lab_quality import compare


CAMERAS = {'c1m2_streets': (2300, 4890, 506), 'c3m2_swamp': (-8192, 7104, 102)}
COMMON = ('base', 'point', 'off', 'toggle', 'slide', 'turn', 'cut', 'return')
FLASH = ('flash_on', 'flash_no_shadow', 'flash_restore_shadow')
DEBUG = {'debug_11': 'GTAO 可见度', 'debug_12': 'SSGI 间接光 ×16', 'debug_13': 'SSR 命中权重'}
EFFECTS = {'gtao': 'GTAO', 'ssgi': 'SSGI', 'ssr': 'SSR', 'ibl': 'IBL 与依赖的 SSR', 'shadow': '投影阴影过滤'}
NAMES = ('原场景', '点灯', '撤灯', '手电切换', '横移', '转身', '切镜', '回位')
LUT = np.arange(256, dtype=np.float32)/255
LUT = np.where(LUT <= .04045, LUT/12.92, ((LUT+.055)/1.055)**2.4)


def require(ok, message):
    if not ok:
        raise ValueError(message)


def read_run(folder, quality):
    manifest = json.loads((folder/'review.json').read_text(encoding='utf-8-sig'))
    require(manifest['schema'] == 1 and manifest['quality'] == quality, 'Invalid review schema or preset')
    require(re.fullmatch('[0-9a-fA-F]{64}', manifest['build']), 'Invalid build hash')
    require(manifest['size'] in ('1280x720', '2560x1440'), 'Unexpected image size')
    expected = set(COMMON)
    require(isinstance(manifest.get('noGrain',False),bool), 'Invalid grain setting')
    paired = manifest.get('pairedDebug',False)
    require(isinstance(paired,bool) and (not paired or manifest.get('noGrain')), 'Invalid diagnostic setting')
    if quality == 3:
        expected.update(prefix+k for k in EFFECTS for prefix in ('no_', 'restore_'))
        if manifest.get('noGrain'):
            expected.update(FLASH)
            expected.update(DEBUG)
        if paired:
            expected.update(key+suffix for key in DEBUG for suffix in ('_off','_restore'))
    maps = {}
    for scene in manifest['maps']:
        name = scene['name']
        require(name in CAMERAS and name not in maps, 'Unexpected or repeated map')
        for field in ('frames', 'poses', 'sha256'):
            require(set(scene[field]) == expected, f'{name} incomplete {field}')
        for key in expected:
            pose = np.array(scene['poses'][key], dtype=float)
            require(pose.shape == (6,) and np.isfinite(pose).all(), 'Invalid pose '+key)
            if key not in ('slide', 'turn'):
                expected_yaw = 90 if key == 'cut' else -90
                require(np.allclose(pose, (*CAMERAS[name], 6, expected_yaw, 0), atol=.02, rtol=0), 'Wrong camera '+key)
            rel = Path(scene['frames'][key])
            require(rel == Path(name, key+'.jpg') and not (folder/rel).is_symlink()
                    and (folder/rel).resolve().is_relative_to(folder.resolve()), 'Wrong image path '+key)
        poses = scene['poses']
        shift = np.subtract(poses['slide'][:2], poses['toggle'][:2])
        require(np.linalg.norm(shift) >= 8, 'Missing slide')
        require(abs((poses['turn'][4]-poses['slide'][4]+180)%360-180) >= 8, 'Missing turn')
        maps[name] = scene
    require(set(maps) == set(CAMERAS), 'Incomplete map set')
    return manifest, maps


def read_image(folder, scene, key, size):
    data = (folder/scene['frames'][key]).read_bytes()
    require(sha256(data).hexdigest() == scene['sha256'][key].lower(), 'Changed capture '+key)
    with Image.open(BytesIO(data)) as im:
        require(im.format == 'JPEG' and im.mode == 'RGB' and im.size == size, 'Wrong JPEG format '+key)
        return np.asarray(im), data


def statistics(rgb):
    # Code values, not scene luminance. Near-black and white are deliberately conservative.
    gray = np.asarray(Image.fromarray(rgb).convert('L'), dtype=np.int16)
    return dict(mean=float(gray.mean()), black_pct=float(100*np.mean(gray <= 3)),
                white_pct=float(100*np.mean(gray >= 252)),
                detail=float((np.abs(np.diff(gray, axis=1)).mean()+np.abs(np.diff(gray, axis=0)).mean())/2))


def absolute(a, b):
    return np.abs(a.astype(np.int16)-b)


def difference(a, b):
    require(a.shape == b.shape, 'Different capture sizes')
    delta = absolute(a,b)
    return dict(mae=float(delta.mean()), changed_pct=float(100*np.mean(delta.max(axis=2) >= 4)))


def viewport(frame):
    # Omit left-hand server notifications and bottom teammate HUD in both presets.
    scale = frame.shape[1]//1280
    return frame[:608*scale,256*scale:]


def receiver(frame):
    # Identical fixed camera to compare-lighting.py. Includes some background.
    scale = frame.shape[1]//1280
    return frame[275*scale:570*scale,550*scale:676*scale]


def summarize(images):
    view = {key: viewport(frame) for key,frame in images.items()}
    info = {key: statistics(frame) for key,frame in view.items()}
    blank = [k for k,v in info.items() if not k.startswith('debug_')
             and max(v['black_pct'], v['white_pct']) >= 99.9]
    area = {k: receiver(images[k]) for k in COMMON[:4]}
    point = difference(area['base'], area['point'])
    off = difference(area['base'], area['off'])
    warnings = []
    if point['mae'] <= max(1, 2*off['mae']):
        warnings.append('点灯响应未明显超过撤灯残差，复核受光范围和光源状态')
    if off['mae'] > 2:
        warnings.append('撤灯后受光区域仍有差异，复核历史残留和动态背景')
    back = difference(view['toggle'],view['return'])
    flashlight = difference(area['off'],area['toggle'])
    if flashlight['mae'] <= max(1, 2*off['mae']):
        warnings.append('手电切换响应偏弱，复核照射方向及光源状态')
    if back['mae'] > max(2, 2*difference(view['base'],view['off'])['mae']):
        warnings.append('切镜回位残差偏大，复核遮挡变化及历史复用')
    return dict(frames=info, blank=blank, warnings=warnings, point_roi=point, off_roi=off,
                return_residual=back, flashlight=flashlight,
                motion=[dict(frames=[a,b], **difference(view[a],view[b]))
                        for a,b in zip(COMMON[3:],COMMON[4:])])


def hotspot(signal,unit):
    patches = np.lib.stride_tricks.sliding_window_view(signal,(9,10)).mean(axis=(2,3))
    y,x = np.unravel_index(patches.argmax(),patches.shape) if patches.max() else (17,17)
    x += 16
    return dict(max_patch=float(patches.max()), box=[int(k*16*unit) for k in (x,y,x+10,y+9)])


def diagnostic_pair(key, enabled, disabled, restored, prefix, dest):
    # scene_composite.hlsl displays visibility (AO darkens) or positive GI/SSR.
    # Require both enabled frames to depart from the off frame in that direction.
    def luma(frame):
        return np.asarray(Image.fromarray(frame).convert('L'),dtype=np.int16)
    a,b,c = map(luma,(enabled,disabled,restored))
    direction = -1 if key == 'debug_11' else 1
    residual = np.abs(a-c)
    raw = np.minimum(direction*(a-b),direction*(c-b))
    corrected = np.maximum(raw-residual,0)
    signal = np.where(corrected >= 4,corrected,0)
    unit = a.shape[1]//1280
    view = viewport(signal)
    blocks = view.reshape(38,16*unit,64,16*unit).mean(axis=(1,3))
    metrics = dict(raw_pct=float(100*np.mean(viewport(raw)>=4)),
                   corrected_pct=float(100*np.mean(view>0)),
                   receiver_pct=float(100*np.mean(receiver(signal)>0)),
                   restore_mae=float(viewport(residual).mean()), preview=prefix, **hotspot(blocks,unit))
    heat = np.zeros_like(a,dtype=np.uint8)
    viewport(heat)[:] = np.minimum(view*8,255)
    Image.fromarray(heat).save(dest/(prefix+'.png'))
    x,y,x2,y2 = metrics['box']
    crop = [frame[y:y2,x:x2] for frame in (enabled,disabled,restored,np.repeat(heat[:,:,None],3,axis=2))]
    Image.fromarray(np.hstack(crop)).save(dest/(prefix+'-crop.png'))
    return metrics


def pair_metrics(a,b,noise):
    # Estimate local response only above the repeat-capture floor. No visibility
    # mask or motion vectors are available, so this never classifies ghosting.
    unit = a.shape[1]//1280
    a,b,noise = map(viewport,(a,b,noise))
    delta = absolute(a,b)
    # Compare 16x16 screen blocks, then locate the largest coherent 160x144 change.
    def blocks(d):
        return d.reshape(38,16*unit,64,16*unit,3).mean(axis=(1,3,4))
    signal = np.maximum(blocks(delta)-blocks(noise)-1,0)
    def small(frame):
        return LUT[np.asarray(Image.fromarray(frame).resize((256,152), Image.Resampling.BOX))]
    return dict(mae=float(delta.mean()), noise_mae=float(noise.mean()),
                active_pct=float(100*np.mean(signal>0)), **hotspot(signal,unit),
                preview_linear=compare(small(a),small(b)))


def inspect_scene(folders, scenes, size, dest):
    name = scenes[0]['name']
    frames = []
    for q,folder,scene in zip((0,3),folders,scenes):
        group = {}
        for key in scene['frames']:
            group[key], data = read_image(folder,scene,key,size)
            (dest/f'{name}-{q}-{key}.jpg').write_bytes(data)
        frames.append(group)
    a,b = frames
    # Preserve the same screen region across lighting changes for fast triage.
    strip = np.vstack([np.hstack([receiver(group[k]) for k in COMMON[:4]]) for group in frames])
    Image.fromarray(strip).save(dest/f'{name}-receiver.png')
    stats = [summarize(group) for group in frames]
    records = []
    def record(title, left, right, noise, motion=False):
        x,y = (frames[0 if q==0 else 1][key] for q,key in (left,right))
        row = dict(title=title, left=list(left), right=list(right), warnings=[], motion=motion)
        if not motion:
            row.update(pair_metrics(x,y,noise))
            if row['active_pct'] < .1 and (left[0] != right[0] or left[1] != 'toggle'):
                row['warnings'].append('响应范围很小，核对材质、探针及遮挡覆盖')
            if row['noise_mae'] > max(1,row['mae']):
                row['warnings'].append('对照残差偏大，难以归因')
            first,last = (stats[0 if q==0 else 1]['frames'][key] for q,key in (left,right))
            for k,label in [('black_pct','暗部'),('white_pct','高光')]:
                if last[k]-first[k] > 1:
                    row['warnings'].append(label+'截断增加超过一个百分点')
            if first['detail'] > 1 and last['detail'] < .8*first['detail']:
                row['warnings'].append('局部亮度梯度下降超过 20%，复核细节')
            diff = np.minimum(absolute(x,y)*8,255).astype('uint8')
            prefix = f'{name}-{len(records)}'
            Image.fromarray(diff).resize((640,360),Image.Resampling.BOX).save(dest/(prefix+'.png'))
            crops = [np.asarray(Image.fromarray(im).crop(row['box'])) for im in (x,y,diff)]
            Image.fromarray(np.hstack(crops)).save(dest/(prefix+'-crop.png'))
            row['preview'] = prefix
        records.append(row)
    repeat = np.maximum(absolute(a['base'],a['off']),absolute(b['base'],b['off']))
    for key,title in zip(COMMON,NAMES):
        matched = np.allclose(scenes[0]['poses'][key],scenes[1]['poses'][key],atol=.02,rtol=0)
        require(matched or key in ('slide','turn','cut'), 'Different cameras '+key)
        record(title,(0,key),(3,key),repeat,not matched or key in ('slide','turn','cut'))
    def ablation(title, enabled, disabled, restored):
        control = absolute(b[enabled],b[restored])
        record(title,(3,disabled),(3,enabled),control)
        records[-1]['restore'] = difference(viewport(b[enabled]),viewport(b[restored]))
        records[-1]['restore_key'] = restored
    for effect,title in EFFECTS.items():
        ablation(title,'point','no_'+effect,'restore_'+effect)
    if 'flash_on' in b:
        ablation('手电开启 · 投影阴影过滤',*FLASH)
    else:
        stats[1]['warnings'].append('缺少手电明确开启时的独立阴影对照，点灯场景无法代替')
    for q in (0,3):
        record(f'档 {q} 切镜回位',(q,'toggle'),(q,'return'),repeat)
        if stats[0 if q==0 else 1]['return_residual']['mae'] > max(2,2*records[-1]['noise_mae']):
            records[-1]['warnings'].append('回位偏差超过重复采集残差，复核历史复用')
    diagnostics = {}
    for key in DEBUG:
        if key in b:
            gray = np.asarray(Image.fromarray(viewport(b[key])).convert('L'))
            # Display-space indicators only. A valid SSR diagnostic may be black.
            mask = gray < 247 if key == 'debug_11' else gray > 8
            metric = diagnostics[key] = dict(display_pct=float(100*np.mean(mask)), paired=key+'_off' in b)
            if metric['paired']:
                metric.update(diagnostic_pair(key,b[key],b[key+'_off'],b[key+'_restore'],name+'-'+key,dest))
    if diagnostics and not diagnostics['debug_11']['paired']:
        stats[1]['warnings'].append('缺少同视图关闭和恢复帧，显示值分布不足以定位实际覆盖')
    if diagnostics and np.array_equal(viewport(b['debug_12']),viewport(b['debug_13'])):
        stats[1]['warnings'].append('SSGI 和 SSR 诊断视图在统计区域内完全相同，需复核接收材质和场景覆盖')
    return dict(name=name, runs={'0':stats[0],'3':stats[1]}, comparisons=records, diagnostics=diagnostics,
                inputs=[dict(quality=q, sha256=s['sha256'],poses=s['poses']) for q,s in zip((0,3),scenes)])

def write_html(report, dest):
    parts = ['''<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>DX11 光照评审</title>
<style>
body{background:#12161c;color:#e3ebf5;font:16px/1.65 system-ui;max-width:1280px;margin:auto;padding:2vw}
h2{margin-top:2em}a{color:#9bdfff}small{color:#acc0d4}table{width:100%;text-align:right}
th,td{padding:4px 8px;border-bottom:1px solid #415064}th:first-child,td:first-child{text-align:left}
details{margin:8px 0;background:#1c2633;padding:12px;border-radius:6px}summary{cursor:pointer}
.warn{color:#ffcc84}.pair{display:grid;grid-template-columns:1fr 1fr;gap:8px}
img{display:block;width:100%}figure{margin:0}figcaption{margin:6px 0}
#hide:checked~main .label{visibility:hidden}
</style><body><h1>DX11 光照评审 · 视觉待复核</h1>''']
    add = parts.append
    add(f'<small>{report["size"]} · {report["build"]} · <a href="results.json">JSON 明细</a></small>')
    add('<p>颗粒已禁用</p>' if report['noGrain'] else '<p class="warn">历史采集未确认禁用颗粒</p>')
    for error in report['hard_errors']:
        add(f'<p class="warn">硬错误 · {escape(error)}</p>')
    add('''<p>档 0 为对照，档 3 为增强。旧路径没有真值地位。点击图片查看原图。
重点检查受光轮廓、暗部层次、漏光和反射残留。JPEG 静帧不能确认连续运动中的拖影。</p>
<p>灰度和平均绝对差（MAE）以 0–255 计。点灯、撤灯、手电取受光区域。其余统计取 720p 下 x≥256、y&lt;608 的场景区域，排除左侧文字和底部队友栏，原图完整保留。
响应面积按分块差异扣除重复拍摄残差及一级灰度估算。SSIM 仅用 256×152 近似线性预览计算。
八倍差图显示原始绝对差。橙色提示供人工排查，差异大小不代表收益。</p>
<input id="hide" type="checkbox"><label for="hide"> 隐藏图片标签</label><main>''')
    for scene in report['maps']:
        name = scene['name']
        add(f'<h2>{escape(name)}</h2><table><tr><th>档位</th><th>点灯</th><th>撤灯</th><th>手电</th><th>回位</th></tr>')
        for q,run in scene['runs'].items():
            add(f'<tr><td>{q}</td>'+''.join(f'<td>{run[k]["mae"]:.2f}</td>'
                for k in ('point_roi','off_roi','flashlight','return_residual'))+'</tr>')
        add('</table>')
        add(f'<details><summary>受光区域 · 原场景 / 点灯 / 撤灯 / 手电切换 · 上排档 0，下排档 3</summary>'
            f'<img style="max-width:768px" src="{name}-receiver.png" alt="受光区域对照"></details>')
        for q,run in scene['runs'].items():
            for warning in run['warnings']:
                add(f'<div class="warn">档 {q} · {escape(warning)}</div>')
        if scene['diagnostics']:
            add('<details><summary>诊断视图 · 分项响应</summary>'
                '<p>显示占比统计 GTAO 灰度低于 247、另两项灰度高于 8 的像素。包含后处理影响，不能当作着色器实际命中率。</p>')
            if report['pairedDebug']:
                add('<p>同视图开、关、恢复三帧中，两次开启均须使 GTAO 变暗或 SSGI、SSR 变亮。'
                    '取较小灰度变化，扣除开启与恢复的灰度差，保留至少 4 级的像素。'
                    '校正占比只反映可辨响应，流动水面等动态背景仍可干扰。</p>')
            for key,metric in scene['diagnostics'].items():
                src = f'{name}-3-{key}.jpg'
                add(f'<h3>{DEBUG[key]} · 显示占比 {metric["display_pct"]:.2f}%</h3>')
                if metric['paired']:
                    prefix = metric['preview']
                    add(f'<p>校正前 {metric["raw_pct"]:.3f}% · 校正后 {metric["corrected_pct"]:.3f}%'
                        f' · 受光区校正后 {metric["receiver_pct"]:.3f}% · 恢复灰度 MAE {metric["restore_mae"]:.3f}</p>'
                        f'<a href="{src}">开启</a> / <a href="{name}-3-{key}_off.jpg">关闭</a> / '
                        f'<a href="{name}-3-{key}_restore.jpg">恢复</a><div class="pair">'
                        f'<figure><figcaption>校正差 ×8</figcaption><a href="{prefix}.png">'
                        f'<img loading="lazy" src="{prefix}.png" alt="校正差"></a></figure>'
                        f'<figure><figcaption>开启 / 关闭 / 恢复 / 校正差 ×8 · {metric["box"]}</figcaption>'
                        f'<img loading="lazy" src="{prefix}-crop.png" alt="局部差"></figure></div>')
                else:
                    add(f'<a href="{src}"><img loading="lazy" src="{src}" alt="{key}"></a>')
            add('</details>')
        for row in sorted(scene['comparisons'], key=lambda r: -len(r['warnings'])):
            add('<details><summary>'+escape(row['title']))
            if row['motion']:
                add(' · 运动帧，仅并列查看')
            else:
                add(f' · MAE {row["mae"]:.2f} · 残差 {row["noise_mae"]:.2f} · 响应 {row["active_pct"]:.2f}%'
                    f' · SSIM {row["preview_linear"]["ssim"]:.4f}')
            for warning in row['warnings']:
                add(f' <span class="warn"> · {escape(warning)}</span>')
            add('</summary><div class="pair">')
            for side in ('left','right'):
                q,key = row[side]
                src = f'{name}-{q}-{key}.jpg'
                stats = scene['runs'][str(q)]['frames'][key]
                add(f'<figure><figcaption><span class="label">档 {q} · {key}</span> · 灰度 {stats["mean"]:.1f}'
                    f' · 暗端 {stats["black_pct"]:.2f}% · 亮端 {stats["white_pct"]:.2f}%</figcaption>'
                    f'<a href="{src}"><img loading="lazy" src="{src}" alt="{side}"></a></figure>')
            if not row['motion']:
                prefix = row['preview']
                add(f'<figure><figcaption>绝对差 ×8</figcaption><img loading="lazy" src="{prefix}.png" alt="差图"></figure>'
                    f'<figure><figcaption>局部对照与差图 · {row["box"]}</figcaption>'
                    f'<img loading="lazy" src="{prefix}-crop.png" alt="局部"></figure>')
            add('</div>')
            if 'restore' in row:
                key = row['restore_key']
                add(f'<a href="{name}-3-{key}.jpg">恢复开关后原图</a> · MAE {row["restore"]["mae"]:.2f}')
            add('</details>')
    add('</main></body></html>')
    (dest/'report.html').write_text('\n'.join(parts), encoding='utf-8')


def review(q0, q3, out):
    require(not out.exists(), 'Use a new output directory')
    first,low = read_run(q0,0)
    second,high = read_run(q3,3)
    require(first['build'].lower() == second['build'].lower(), 'Different builds')
    require(first['size'] == second['size'], 'Different image sizes')
    require(first.get('noGrain',False) == second.get('noGrain',False), 'Different grain settings')
    size = tuple(map(int, first['size'].split('x')))
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as temp:
        dest = Path(temp)/'report'
        dest.mkdir()
        maps = [inspect_scene((q0,q3),(low[name],high[name]),size,dest) for name in CAMERAS]
        errors = [f'{scene["name"]} q{q} {key} 画面近乎全黑或全白'
                  for scene in maps for q,run in scene['runs'].items() for key in run['blank']]
        scale = size[0]//1280
        report = dict(schema=1, build=first['build'], size=first['size'], maps=maps,
                      noGrain=first.get('noGrain',False),
                      pairedDebug=second.get('pairedDebug',False),
                      viewport_xyxy=[256*scale,0,size[0],608*scale],
                      receiver_xyxy=[550*scale,275*scale,676*scale,570*scale],
                      hard_errors=errors, visual_verdict='pending')
        (dest/'results.json').write_text(json.dumps(report,ensure_ascii=False,allow_nan=False,indent=2),
                                         encoding='utf-8')
        write_html(report,dest)
        dest.rename(out)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('q0',type=Path)
    parser.add_argument('q3',type=Path)
    parser.add_argument('--out',required=True,type=Path)
    args = parser.parse_args()
    try:
        report = review(args.q0,args.q3,args.out)
    except (OSError, ValueError, KeyError, TypeError, AttributeError, OverflowError) as error:
        parser.exit(1, f'Invalid review evidence: {error}\n')
    print(f'{args.out/"report.html"} | visual verdict pending | hard errors: {len(report["hard_errors"])}')
    return 2 if report['hard_errors'] else 0


if __name__ == '__main__':
    raise SystemExit(main())
