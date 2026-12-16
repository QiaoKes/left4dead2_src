"""Deterministic per-channel, tile, and temporal comparison of paired render outputs."""
import argparse
import base64
import hashlib
from html import escape
import io
import json
from pathlib import Path
import struct
import sys

import numpy as np
from PIL import Image


def read(path):
    if path.suffix.lower() != '.dds':
        with Image.open(path) as img:
            if img.mode not in ('RGB', 'RGBA', 'L', 'I;16', 'F'):
                raise ValueError(f'{path}: unsupported channel layout {img.mode}')
            pixels = np.array(img)
            return img.mode, pixels if pixels.ndim == 3 else pixels[..., None]
    raw = path.read_bytes()
    if len(raw) < 128 or raw[:4] != b'DDS ' or struct.unpack_from('<I', raw, 4)[0] != 124:
        raise ValueError('invalid DDS')
    h, w = struct.unpack_from('<II', raw, 12)
    if not w or not h or struct.unpack_from('<I', raw, 28)[0] > 1:
        raise ValueError('expected a single 2D subresource')
    fourcc = raw[84:88]
    offset = 128
    if fourcc == b'DX10':
        offset = 148
        fmt, dim, flags, count, _ = struct.unpack_from('<5I', raw, 128)
        if dim != 3 or count != 1 or flags & 4:
            raise ValueError('array/cube replay output not supported')
    elif fourcc == b'\0'*4:
        masks = struct.unpack_from('<5I', raw, 88)
        fmt = {(32,255,65280,16711680,4278190080):28,
               (32,16711680,65280,255,4278190080):87}.get(masks)
    else:
        fmt = {113:10,114:41,116:2}.get(struct.unpack_from('<I', raw, 84)[0])
    if fmt in (44,45):
        packed = np.frombuffer(raw, '<u4', offset=offset).reshape(h,w)
        # Keep integer depth codes and stencil separate. Never compare a packed
        # D24S8 difference as a single intensity.
        return 'D24S8', np.stack((packed & 0xffffff, packed >> 24), axis=2)
    formats = {2:('<f4',4),10:('<f2',4),28:('u1',4),29:('u1',4),40:('<f4',1),
               41:('<f4',1),55:('<u2',1),56:('<u2',1),87:('u1',4),91:('u1',4)}
    if fmt not in formats:
        raise ValueError(f'unsupported DXGI format {fmt}')
    dtype, channels = formats[fmt]
    return f'DXGI-{fmt}', np.frombuffer(raw, dtype, offset=offset).reshape(h,w,channels)


def stats(error):
    h,w,c = error.shape
    peak = error.max(axis=2)
    y,x = np.unravel_index(peak.argmax(),peak.shape)
    changed = peak != 0
    # Include partial tiles, but normalize by their actual size.
    ys, xs = np.arange(0,h,64), np.arange(0,w,64)
    totals = np.add.reduceat(np.add.reduceat(peak,ys,axis=0),xs,axis=1)
    mean = totals / np.outer(np.minimum(64,h-ys),np.minimum(64,w-xs))
    r,s = np.unravel_index(mean.argmax(),mean.shape)
    return dict(changedPixels=int(changed.sum()), meanAbs=error.mean(axis=(0,1)).tolist(),
                maxAbs=error.max(axis=(0,1)).tolist(), p99Peak=float(np.quantile(peak,.99)),
                peakXY=[int(x),int(y)] if changed.any() else None,
                worstTileXY=[int(xs[s]),int(ys[r])] if changed.any() else None,
                worstTileMean=float(mean[r,s]))


def png(image):
    buf = io.BytesIO()
    image.save(buf, format='PNG')
    return 'data:image/png;base64,' + base64.b64encode(buf.getvalue()).decode('ascii')


def panel(a, b, fmt, error):
    """Render both inputs on a shared scale and zoom around the largest error."""
    h, w = a.shape[:2]
    y, x = np.unravel_index(error.argmax(), error.shape)
    left = max(0, min(x-24, w-48))
    top = max(0, min(y-24, h-48))
    crop = (left, top, min(w, left+48), min(h, top+48))
    if np.issubdtype(a.dtype, np.floating):
        low, high = min(a.min(), b.min()), max(a.max(), b.max())
    else:
        low, high = 0, {'depth': 0xffffff, 'stencil': 255}.get(fmt, np.iinfo(a.dtype).max)

    def preview(raw):
        if raw.shape[2] == 1:
            raw = raw[:, :, 0]
        else:
            raw = raw[:, :, [2, 1, 0]] if fmt in ('DXGI-87', 'DXGI-91') else raw[:, :, :3]
        mapped = (raw.astype(float)-float(low)) * (255/(float(high)-float(low) or 1))
        return Image.fromarray(np.clip(mapped, 0, 255).astype(np.uint8))

    peak = float(error.max())
    heat = (error * (255/(peak or 1))).astype(np.uint8)
    diff = Image.fromarray(np.stack([heat, heat//3, np.zeros_like(heat)], axis=2))
    tiles = []
    for title, image in [('参考', preview(a)), ('候选', preview(b)), ('绝对误差', diff)]:
        zoom = image.crop(crop)
        image.thumbnail((640, 360))
        tiles.append(f'<figure><figcaption>{title}</figcaption><img src="{png(image)}" alt="{title}">'
                     f'<img class="zoom" src="{png(zoom)}" alt="局部放大"></figure>')
    return (f'<p>峰值 {peak:g} · 像素 ({x}, {y}) · 局部区域左上角 ({left}, {top}) · '
            '亮度按本图峰值归一化，颜色预览只显示 RGB。</p><section>' + ''.join(tiles) + '</section>')


def html_report(path, title, summary, rows, panels):
    with path.open('x', encoding='utf8') as stream:
        stream.write(f'''<!doctype html><html lang="zh"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>{escape(title)}</title>
<style>body{{max-width:1120px;margin:4% auto;padding:0 3%;font:16px/1.6 system-ui;background:#111820;color:#eef4fa}}
small,th{{color:#79ddc3}}section{{display:grid;grid-template-columns:repeat(3,1fr);gap:12px}}
figure{{margin:0;min-width:0}}img{{display:block;width:100%;margin:10px 0;background:#080d11}}
.zoom{{image-rendering:pixelated}}table{{width:100%;border-collapse:collapse}}td,th{{text-align:left;
border-bottom:1px solid #304050;padding:6px;overflow-wrap:anywhere}}p{{overflow-wrap:anywhere}}</style>
<small>RENDER LAB</small><h1>{escape(title)}</h1><p>{escape(summary)}</p>''')
        for label, content in panels:
            stream.write(f'<h2>{escape(label)}</h2>{content}')
        stream.write('<table>')
        for index, row in enumerate(rows):
            tag = 'td' if index else 'th'
            stream.write('<tr>'+''.join(f'<{tag}>{escape(str(v))}</{tag}>' for v in row)+'</tr>')
        stream.write('</table></html>')


def compare(left, right, html=None):
    rows = []
    panels = []
    shown = set()
    table = [('序号', '附件', '差异像素', '空间峰值', '帧间峰值', '参考 / 候选')]
    if len(left) != len(right) or not left:
        raise ValueError('expected equal nonempty frame lists')
    previous = None
    for ref, test in zip(left,right):
        fmt,a = read(ref)
        other,b = read(test)
        if fmt != other or a.shape != b.shape:
            raise ValueError(f'incompatible inputs {fmt} {a.shape} vs {other} {b.shape}')
        if not np.isfinite(a).all() or not np.isfinite(b).all():
            raise ValueError('nonfinite input')
        delta = b.astype(np.float64)-a.astype(np.float64)
        item = dict(paths=[str(ref),str(test)], format=fmt, shape=list(a.shape),
                    sha256=[hashlib.sha256(p.read_bytes()).hexdigest() for p in (ref,test)],
                    spatial=stats(np.abs(delta)))
        if previous is not None:
            if previous.shape != delta.shape or rows[-1]['format'] != fmt:
                raise ValueError('sequence layout changed')
            item['temporal'] = stats(np.abs(delta-previous))
        if fmt == 'D24S8':
            item['planes'] = {}
        for name, channels in ([('depth', slice(0, 1)), ('stencil', slice(1, 2))]
                               if fmt == 'D24S8' else [(fmt, slice(None))]):
            d = delta[:, :, channels]
            metrics = item if fmt != 'D24S8' else dict(spatial=stats(np.abs(d)))
            if fmt == 'D24S8':
                if previous is not None:
                    metrics['temporal'] = stats(np.abs(d-previous[:, :, channels]))
                item['planes'][name] = metrics
            s = metrics['spatial']
            table.append((len(rows), name, s['changedPixels'], max(s['maxAbs']),
                          max(metrics['temporal']['maxAbs']) if previous is not None else '—',
                          f'{ref.name} / {test.name}'))
            if html and name not in shown and s['changedPixels']:
                shown.add(name)
                panels.append((f'{name} · 首个差异序号 {len(rows)}',
                               panel(a[:, :, channels], b[:, :, channels], name, np.abs(d).max(axis=2))))
        rows.append(item)
        previous = delta
    first = next((i for i,r in enumerate(rows) if r['spatial']['changedPixels']), None)
    if html:
        html_report(html, '附件对照', f'{len(rows)} 对输入 · 序号从 0 开始 · ' +
                    ('完全一致' if first is None else f'首次差异在序号 {first}'), table, panels)
    return dict(frames=rows, identical=first is None, firstDifference=first)


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', nargs='+', required=True, type=Path)
    parser.add_argument('--candidate', nargs='+', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--html', type=Path)
    args=parser.parse_args()
    try:
        result=compare(args.reference,args.candidate,args.html)
        with args.output.open('x',encoding='utf8') as out:
            json.dump(result,out,indent=2,allow_nan=False)
        print('frames', len(result['frames']), 'changed pixels', [r['spatial']['changedPixels'] for r in result['frames']])
        sys.exit(0 if result['identical'] else 2)
    except (OSError,ValueError,struct.error) as exc:
        sys.exit(str(exc))
