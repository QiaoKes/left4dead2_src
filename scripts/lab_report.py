"""Static local report. Reference and control images are deliberately labelled separately."""
from html import escape
from pathlib import Path
import json
import numpy as np
if __package__:
    from .lab_effects import references, read
else:
    from lab_effects import references, read


def previews(out):
    from PIL import Image
    refs = references()
    images = {}
    for path in sorted(out.glob('*.rgba')):
        name = path.stem
        value = read(out, name)
        images[name] = value[..., :3]
        if name == 'shadow':
            images['shadow_base'] = np.repeat(value[..., 3:], 3, axis=-1)
    def save(name, pixels):
        Image.fromarray(np.rint(np.clip(pixels,0,1)*255).astype('uint8')).save(out / (name+'.png'))
    for name, frame in images.items():
        save(name+'-actual', frame)
        if name in refs:
            save(name+'-expected', refs[name])
            save(name+'-diff', np.abs(refs[name]-frame)*10)
    save('smaa_base-actual', refs['smaa_base'])


def write(out: Path, report):
    payload = json.dumps(report, indent=2, ensure_ascii=False, allow_nan=False)
    rows = ['''<!doctype html><html lang="zh"><meta charset="utf-8">
<title>Render Lab · DX11</title><style>
body{max-width:1150px;margin:3em auto;background:#10171e;color:#e5ebf1;font:15px system-ui}
header,article,details{background:#192530;padding:18px;margin:12px;border-radius:10px}
h1,h2,p{margin:6px 0 14px}h2{font-size:18px}a,.ok{color:#67d6af}.bad{color:#ff9685}
figure{display:inline-block;margin:0 14px 5px 0}img{width:158px;image-rendering:pixelated}
td,th{text-align:right;padding:5px 14px;font-variant-numeric:tabular-nums}td:first-child{text-align:left}
small,figcaption{color:#acc1d2}summary{cursor:pointer}code{overflow-wrap:anywhere}
</style><header><h1>Render Lab · DX11</h1>''']
    cases = report['cases']
    passed = sum(r['passed'] for r in cases)
    rows.append(f"<h2>{escape(report['backend'])} · {passed}/{len(cases)} 通过 · {report['seconds']:.2f} 秒</h2>")
    rows.append('<p>先看失败项。展开数值查看区域误差和阈值。图像为线性 RGB 预览，原始浮点值用于判定。</p>')
    rows.append('<a href="results.json">完整指标与来源</a> · <a href="#gallery">中间缓冲</a></header>')
    hw = report.get('hardware')
    if hw:
        rows.append('<details open><summary>'+escape(hw['adapter'])+' · 每次提交耗时（微秒）</summary>')
        rows.append('<table><tr><th>负载<th>CPU P95<th>GPU P50<th>GPU P95<th>GPU P99<th>有效批次')
        for item in hw['workloads']:
            cpu, gpu = item['cpu_submit_ms'], item['gpu_ms']
            rows.append('<tr><td>'+escape(item['name'])+''.join(f'<td>{v*1000:.4f}' for v in
                         [cpu['p95'],gpu['p50'],gpu['p95'],gpu['p99']])+f"<td>{gpu['count']}")
        rows.append('</table><small>64×64 合成输入。CPU 列只计提交，GPU 列为批内单次平均耗时的分位数。</small></details>')
    def image(name, label):
        if (out/(name+'.png')).is_file():
            rows.append(f'<figure><img src="{escape(name)}.png" alt="{escape(name)}"><figcaption>{escape(label)}</figcaption></figure>')
    for case in sorted(cases, key=lambda c: c['passed']):
        name = case['name']
        status = '<span class="ok">通过</span>' if case['passed'] else '<span class="bad">失败</span>'
        if case.get('verdict') == 'inconclusive':
            status = '<span style="color:#ffc76e">波动待复核</span>'
        if name.startswith('golden_') and case['passed']:
            continue
        rows.append(f'<article><h2>{status}　{escape(name)}</h2>')
        key = case.get('image', name)
        if name.startswith('golden_') and name.endswith('.rgba'):
            source = name[len('golden_'):-5]
            key = name
            from PIL import Image
            ref = read(Path(report['golden']), source)
            actual = read(out, source)
            delta = np.abs(actual-ref).max(axis=2) / case['metrics']['tolerance']
            for kind, pixels in [('actual',actual[..., :3]),('expected',ref[..., :3]),
                                 ('diff',np.stack((delta,0*delta,0*delta),axis=-1))]:
                Image.fromarray(np.rint(np.clip(pixels,0,1)*255).astype('uint8')).save(out/(key+'-'+kind+'.png'))
        if name in ('shadow','smaa','bloom'):
            image(name+'_base-actual','关闭增强')
        controls = {'gi_seq7':'gi_raw7', 'ao_contact':'ao_open', 'gi_blocked':'gi_lit',
                    'gi_off':'gi_lit', 'composite_final':'composite_base', 'ssr_hit':'ssr_miss'}
        if key in controls:
            image(controls[key]+'-actual','对照')
        image(key+'-expected','参考')
        image(key+'-actual','实测')
        image(key+'-diff','误差 / 容差' if 'regions' in case or key.startswith('golden_') else 'RGB 绝对误差 ×10')
        metrics = case.get('metrics',{})
        summary = '　'.join(f'{k} {metrics[k]:.5g}' for k in
            ('mae','mae_gain_pct','ssim','flip_mean','flicker_mae','max_error') if k in metrics)
        if key in ('smaa','bloom','shadow') and hw:
            costs = {w['name']: w['gpu_ms']['p95'] for w in hw['workloads']}
            labels = ('smaa_edges','smaa_weights','smaa') if key == 'smaa' else (key,)
            summary += '　GPU P95（μs） ' + ' / '.join(f'{k} {1000*costs[k]:.4f}' for k in labels)
        rows.append('<p>'+escape(summary)+'</p>')
        rows.append('<details><summary>数值与判据</summary><pre>'+
                    escape(json.dumps(case,indent=2,ensure_ascii=False))+'</pre></details></article>')
    rows.append('<details id="gallery"><summary>全部线性 RGB 预览，超出 0～1 的值仅在预览时截断</summary>')
    for path in sorted(out.glob('*.rgba')):
        image(path.stem+'-actual',path.stem)
    rows.append('</details></html>')
    (out/'report.html').write_text('\n'.join(rows), encoding='utf8')
    (out/'results.json').write_text(payload, encoding='utf8')
