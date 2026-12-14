"""Read-only lighting_sources audit. RGB differences are 8-bit JPEG code values, not a quality score."""
import argparse
import csv
import hashlib
import json
from pathlib import Path, PureWindowsPath
import re
import shlex

import numpy as np
from PIL import Image


ROOT = Path(__file__).resolve().parents[1] / 'build/perf'
MODULES = {'engine.dll', 'shaderapidx11.dll', 'materialsystem.dll', 'client.dll', 'server.dll', 'stdshader_dx9.dll'}
STATIC = ['light_before', 'light_point', 'light_off', 'light_toggle']
TURN = [f'light_turn_{i:02}' for i in range(13)]
MAPS = {'c1m2_streets': (2300, 4890, 506), 'c3m2_swamp': (-8192, 7104, 102)}
HIGH = '+gpu_level 3 +gpu_mem_level 2 +mat_bumpmap 1 +mat_specular 1 +r_flashlightdepthtexture 1'
ROI = (550, 275, 676, 570)  # Receiver and some background at 1280x720, fixed camera only.


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def options(text, folder, run):
    # Only accept the driver's stock command. Exact matching rejects extra
    # overrides, duplicate keys, VPKs, and changes to the isolation flags.
    args = [a.strip('"') for a in shlex.split(text, posix=False)]
    def value(key):
        require(args.count(key) == 1 and args.index(key)+1 < len(args), 'Missing or duplicate ' + key)
        return args[args.index(key)+1]

    width, height, quality = (int(value(k)) for k in ('-w', '-h', '-dx11quality'))
    require((width, height) in ((1280, 720), (2560, 1440)) and quality in range(4), 'Unsupported preset or size')
    view = int(value('-dx11scene')) if '-dx11scene' in args else 0
    require(0 <= view <= 14, 'Invalid scene view')
    root = folder / 'empty'
    require(root.is_dir() and not root.is_symlink() and not any(root.iterdir())
            and Path(value('-pbrpackroot')) == root.absolute(), 'Missing or nonempty private pack root')
    base = (f'-game left4dead2 -localbaseline -insecure -windowed -noborder -w {width} -h {height} '
            f'-novid -nojoy -nobreakpad -testscript vis_{run}.txt -condebug -perfbackground '
            f'-dx11stats -dx11quality {quality} -nomouse -dx11smaa 0 -pbrpackroot').split() + [str(root.absolute())]
    if view:
        base += ['-dx11scene', str(view)]
    high = '+gpu_level' in args
    suffix = (HIGH.split() if high else []) + ['+sv_lan', '1']
    overrides = {'': [], 'shadowfilter': ['-dx11legacyshadowfilter']}
    overrides.update({k: ['-dx11'+k, '0'] for k in ('ssgi', 'gtao', 'ssr', 'pbr')})
    omit = next((k for k, v in overrides.items() if args == base + v + suffix), None)
    require(omit is not None and (not omit or quality == 3), 'Unexpected options or multiple overrides')
    return dict(size=(width, height), quality=quality, sceneView=view, highInputs=high, omit=omit)


def validate_log(log, cfg):
    q, omit, view = cfg['quality'], cfg['omit'], cfg['sceneView']
    width, height = cfg['size']
    pbr = int(q >= 1 and omit != 'pbr')
    ao, gi = int(q >= 2 and omit != 'gtao'), int(q >= 2 and omit != 'ssgi')
    ssr = int(q == 3 and pbr and omit != 'ssr')
    settings = f'DX11: quality={q} pbr={pbr} ibl={pbr} gtao={ao} ssgi={gi} ssr={ssr} smaa=0'
    require(re.findall(r'^ShaderAPI: connected (.+)$', log, re.M) == ['shaderapidx11.dll']
            and re.findall(r'^DX11: quality=.*$', log, re.M) == [settings]
            and f'DX11: first Present succeeded ({width}x{height})' in log, 'Unexpected backend or actual settings')
    require(not re.search(r'^DX11_PBR draw=|^Unknown command: |DX11: cannot upload texture|AN ERROR HAS OCCURR?ED'
                          r'|column = \(\d+\) : error |FAILED to call script think function', log, re.M), 'Unexpected PBR or script failure')
    modes = re.findall(r'^DX11_SCENE frame=\d+ size=(\d+x\d+) mode=(\d+) ', log, re.M)
    require(set(modes) == ({(f'{width}x{height}', str(view))} if view or ao or gi or ssr else set()), 'Wrong scene pass')
    shadows = re.findall(r'^DX11: sampled flashlight shadow depth (\d+x\d+), filter ([\d.]+) area=(\d+)$', log, re.M)
    require(shadows or not (cfg['highInputs'] or omit == 'shadowfilter'), 'No shadow evidence')
    for _, radius, area in shadows:
        require(int(area) == int(q >= 2 and omit != 'shadowfilter' and 0 < float(radius) <= 3), 'Wrong shadow filter')
    return [(size, diameter) for size, diameter, _ in shadows]


def inspect(scenario, console, run):
    # Normalize only the driver prefix and the old label for impulse 100.
    # This command toggles the flashlight, whose initial state is not guaranteed.
    shots = [s for s in scenario.splitlines() if s.startswith('jpeg ')]
    require(all(s.startswith(f'jpeg vis_{run}_') for s in shots), 'Wrong script run ID')
    scenario = scenario.replace(f'jpeg vis_{run}_', 'jpeg ').strip()
    names = re.findall(r'^jpeg (\w+) 100$', scenario, re.M)
    frames = ['light_toggle' if n == 'light_flash' else n for n in names]
    require(frames in (STATIC, STATIC + TURN), 'Missing/reordered frames')
    require((frames == STATIC) == ('// MOTION' in scenario.splitlines()), 'Truncated motion sequence')
    require(len(re.findall(r'^getpos\njpeg ', scenario, re.M)) == len(names), 'Missing scripted camera check')
    maps = re.findall(r'^map (\w+) coop$', scenario, re.M)
    require(len(maps) == 1 and maps[0] in MAPS, 'Unexpected lighting map')
    scene = maps[0]
    sequence = [s for s in scenario.splitlines() if s.startswith(('mat_force_tonemap_scale ', 'jpeg ',
                'ent_fire point_source ', 'impulse ', 'echo LIGHTING_SOURCES_END'))]
    expected = ['mat_force_tonemap_scale 1', 'jpeg light_before 100', 'ent_fire point_source TurnOn',
                'jpeg light_point 100', 'ent_fire point_source TurnOff', 'jpeg light_off 100',
                'impulse 100', f'jpeg {names[3]} 100', 'mat_force_tonemap_scale 0']
    require(sequence == expected + [f'jpeg {n} 100' for n in names[4:]] + ['echo LIGHTING_SOURCES_END'],
            'Unexpected exposure or light sequence')
    rows = iter(s.strip() for s in console.splitlines() if s.startswith(('Map: ', 'RECEIVER ', 'POINT_SOURCE ',
                'setpos ', "Wrote 'screenshots/", 'LIGHTING_SOURCES_END')))
    require(next(rows, '') == 'Map: '+scene and next(rows, '') == 'RECEIVER models/survivors/survivor_gambler.mdl',
            'Missing or wrong receiver/map')
    poses = []
    for i, name in enumerate(names):
        if i == 1:
            require(next(rows, '') == 'POINT_SOURCE true', 'No point source')
        line = next(rows, '')
        require(line.startswith('setpos ') and ';setang ' in line, 'Missing camera '+name)
        pose = list(map(float, line.replace(';setang ', ' ').split()[1:]))
        yaw = -90 + (min(i-4, 16-i) if i >= 4 else 0)
        require(len(pose) == 6 and np.allclose(pose, (*MAPS[scene], 6, yaw, 0), atol=.01, rtol=0), 'Camera mismatch '+name)
        require(next(rows, '').startswith(f"Wrote 'screenshots/vis_{run}_{name}.jpg'"), 'Wrong capture '+name)
        poses.append(pose)
    require(next(rows, '') == 'LIGHTING_SOURCES_END' and next(rows, None) is None, 'Incomplete or extra capture')
    if len(poses) > 4:
        require(np.allclose(poses[4:10], poses[:10:-1], atol=.01, rtol=0), 'Return angles differ')
    return scene, scenario.replace('jpeg light_flash ', 'jpeg light_toggle '), dict(zip(frames, names)), poses


def capture(run, root=ROOT):
    require(re.fullmatch('[0-9a-f]{10}', run), 'Expected ten-digit hexadecimal run suffix')
    folder = root / ('lighting_sources-vis_' + run)
    def read(name):
        return (folder / name).read_text(encoding='utf-8-sig', errors='replace')

    require(read('exit.txt').strip() == '0', 'Nonzero client exit')
    cfg = options(read('args.txt'), folder, run)
    console = read('console.log')
    shadows = validate_log(read('game.log') + '\n' + console, cfg)
    scene, script, names, poses = inspect(read('scenario.txt'), console, run)
    rows = list(csv.DictReader(read('hashes.csv').splitlines()))
    hashes = {PureWindowsPath(r['Path']).name.lower(): r['Hash'].lower() for r in rows}
    require(len(rows) == len(MODULES) and hashes.keys() == MODULES
            and all(r['Algorithm'] == 'SHA256' and re.fullmatch('[0-9a-fA-F]{64}', r['Hash']) for r in rows),
            'Invalid six-module hash manifest')
    config = folder / 'before.cfg'
    before = hashlib.sha256(config.read_bytes()).hexdigest() if config.exists() else None
    require({p.stem for p in folder.glob('*.jpg')} == set(names.values()), 'Missing or extra JPEGs')
    return dict(run=run, folder=folder, cfg=cfg, scene=scene, hashes=hashes, script=script, names=names,
                poses=poses, before=before, shadows=shadows,
                sources=re.findall(r'^DX11_MODEL_DYNAMIC .+$', console, re.M))


def pair(a, b):
    for key in ('hashes', 'script', 'before', 'shadows'):
        require(a[key] == b[key], 'Different '+key)
    require(a['run'] != b['run'], 'Expected two independent captures')
    require(np.allclose(a['poses'], b['poses'], atol=.01, rtol=0), 'Different cameras')
    changes = [k for k in a['cfg'] if a['cfg'][k] != b['cfg'][k]]
    require(changes in (['quality'], ['omit']), 'Change only one preset or one lighting effect, keep diagnostics fixed')
    if changes == ['omit']:
        require(not a['cfg']['omit'] or not b['cfg']['omit'], 'Cannot compare two different exclusions')
        return a['cfg']['omit'] or b['cfg']['omit']
    return 'quality'


def pixels(c, frame):
    with Image.open(c['folder'] / (c['names'][frame]+'.jpg')) as im:
        require(im.format == 'JPEG' and im.mode == 'RGB' and im.size == c['cfg']['size'], 'Unexpected image '+frame)
        return np.asarray(im, dtype=np.uint8)


def difference(first, second):
    delta = np.abs(first.astype(np.int16) - second)
    return dict(rgbMAD=round(float(delta.mean()), 5), peak=int(delta.max()),
                changedPixels=int(np.count_nonzero(delta.any(axis=2))))


def block_delta(first, second):
    # Average before subtracting to limit grain. Exclude the lower HUD strip.
    # Keep dynamic scenery and any text above it, so this is descriptive only.
    scale = first.shape[1] // 1280
    def means(image):
        return image[:600*scale].reshape(60, 10*scale, 128, 10*scale, 3).mean((1, 3, 4))
    values = np.abs(means(first) - means(second))
    return dict(zip(('median', 'p95', 'p99'), np.percentile(values, [50, 95, 99]).round(4).tolist()))


def summary(c):
    scale = c['cfg']['size'][0] // 1280
    x0, y0, x1, y1 = box = [v * scale for v in ROI]
    torso = [pixels(c, frame)[y0:y1, x0:x1].copy() for frame in STATIC]
    means = [im.mean(axis=(0, 1)) for im in torso]
    returns = []
    if TURN[0] in c['names']:
        for i in range(6):
            returns.append(difference(pixels(c, TURN[i]), pixels(c, TURN[12-i]))['rgbMAD'])
    return dict(run=c['run'], **c['cfg'], dynamicSources=c['sources'], receiverBox=box,
                receiverRGB={k: rgb.round(4).tolist() for k, rgb in zip(STATIC, means)},
                pointGainRGB=(means[1]-means[0]).round(4).tolist(),
                pointResponse=difference(torso[0], torso[1]), offResidual=difference(torso[0], torso[2]),
                toggleResponse=difference(torso[2], torso[3]), returnRgbMAD=returns)


def viewer(a, b):
    """A local-only, movable split between the original screenshots."""
    change = pair(a, b)
    require(a['folder'].parent == b['folder'].parent, 'Different evidence roots')
    root = a['folder'].parent
    dest = root / f"lighting-{a['run']}-{b['run']}.html"
    frames = [[frame, *[(c['folder'].name + '/' + c['names'][frame] + '.jpg') for c in (a, b)]]
              for frame in a['names']]
    def label(c):
        return f"{c['run']} · 档 {c['cfg']['quality']} · " + (('关闭 ' + c['cfg']['omit']) if c['cfg']['omit'] else '预设')
    title = f"{a['scene']} / {change} / 分项 {a['cfg']['sceneView']}"
    dest.write_text(f"""<!doctype html><html lang="zh"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>{title}</title>
<style>
body{{background:#15181d;color:#eef3f7;font:16px system-ui;margin:2% auto;width:96%;max-width:1600px}}
header,footer{{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}}
main{{position:relative;margin:12px 0;aspect-ratio:16/9}}img{{width:100%;position:absolute}}
#edge{{position:absolute;top:0;bottom:0;width:1px;background:white;left:50%}}
input{{width:100%}}select,button{{padding:6px;font:inherit}}p{{color:#bbc9d7}}
</style><header><strong>{title}</strong><select aria-label="帧" id="frame"></select></header>
<p>拖动滑块对照原始截图。点光测试使用临时角色，往返转动时已恢复自动曝光。</p>
<footer><span>{label(a)}</span><span>{label(b)}</span></footer>
<main><img id="right" alt="右侧"><img id="left" alt="左侧"><div id="edge"></div></main>
<input id="slider" type="range" aria-label="分割线" value="50"><script>
const frames={json.dumps(frames)}, el=id=>document.getElementById(id);
frames.forEach(([name],i)=>el('frame').add(new Option(name,i)));
function show(){{const [,a,b]=frames[el('frame').selectedIndex];el('left').src=a;el('right').src=b}}
function split(){{const x=el('slider').value;el('left').style.clipPath='inset(0 '+(100-x)+'% 0 0)';el('edge').style.left=x+'%'}}
el('frame').onchange=show;el('slider').oninput=split;show();split();
</script></html>""", encoding='utf-8')
    return dest


def report(a, b=None):
    change = pair(a, b) if b else None
    result = dict(map=a['scene'], change=change, diagnostic=bool(a['cfg']['sceneView']),
                  scriptSha256=hashlib.sha256(a['script'].encode()).hexdigest(), modules=a['hashes'],
                  captures=[summary(a)])
    if b:
        result['captures'].append(summary(b))
        result['frames'] = {}
        for frame in a['names']:
            left, right = pixels(a, frame), pixels(b, frame)
            result['frames'][frame] = dict(**difference(left, right), blockMeanDelta=block_delta(left, right))
    return result


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('reference', help='lighting_sources-vis_ suffix')
    cli.add_argument('candidate', nargs='?', help='omit for a single run, including -SceneView 5')
    cli.add_argument('--html', action='store_true', help='write a local split viewer next to the evidence folders')
    args = cli.parse_args()
    try:
        a = capture(args.reference)
        b = capture(args.candidate) if args.candidate else None
        result = report(a, b)
        if args.html:
            require(b is not None, 'Need two runs for --html')
            result['viewer'] = str(viewer(a, b))
        print(json.dumps(result, indent=2))
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as error:
        cli.error(str(error))
