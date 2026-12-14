"""Independent analytic and supersampled expectations for the 64² DX11 fixtures."""
import numpy as np
if __package__:
    from .lab_quality import compare, temporal
else:
    from lab_quality import compare, temporal


def read(out, name):
    path = out / (name + '.rgba')
    if path.stat().st_size != 64*64*16:
        raise ValueError(f'Invalid float4 buffer: {name}')
    image = np.fromfile(path, '<f4').reshape(64, 64, 4)
    if not np.isfinite(image).all():
        raise ValueError(f'Nonfinite image: {name}')
    return image


def rgb(x):
    return np.repeat(x[..., None], 3, axis=-1)


def point_source(u, v):
    distance = np.sqrt(((u-.5)*8)**2 + ((v-.5)*8)**2 + 4)
    falloff = np.where(distance <= 4, 2 / distance**3, 0)
    return falloff[..., None] * [4, 2, 1]


def references():
    y, x = np.indices((64, 64))
    u, v = (x+.5)/64, (y+.5)/64
    half_cos_sq = .5*(1+u)
    a2 = (.3+.7*v)**4
    distribution = a2 / (1+(a2-1)*half_cos_sq)**2
    visibility = .5 / (u + np.sqrt(u*u + a2*(1-u*u)))
    fresnel = .04+.96*(1-np.sqrt(half_cos_sq))**5
    brdf = (rgb(1-fresnel)*[.6,.4,.2]+rgb(fresnel*distribution*visibility))*rgb(u)
    t = np.clip((u-.125)/.75, 0, 1)
    fade = t*t*(3-2*t)
    limit = np.minimum.reduce([x/8, (63-x)/8, y/4, (63-y)/4, np.ones_like(u)])
    refract = np.stack([u+.125*limit, v-.0625*limit, u+v-2*u*v], axis=2)
    # The occluder is an infinite half plane. Integrate the square footprint exactly.
    shadow = np.clip(.5+(x+.5+v-.5-32)/2.5, 0, 1)
    # Integrate horizontal coverage exactly at each of 256 independent subpixel rows.
    coverage = sum(np.clip(x+1-10.2-.61*(y+(k+.5)/256), 0, 1) for k in range(256))/256
    binary = (x+.5 > 10.2+.61*(y+.5)).astype(float)
    bloom = np.zeros_like(u)
    bloom[24:40, 24:40] = .3
    kernel = [.01621622,.05405405,.12162162,.19459459,.22702703,
              .19459459,.12162162,.05405405,.01621622]
    blurred = np.apply_along_axis(lambda row: np.convolve(row, kernel, 'same'), 1, bloom)
    vertical = np.apply_along_axis(lambda col: np.convolve(col, kernel, 'same'), 0, blurred)
    meter = np.full_like(u, np.log2(.001))
    meter[24:40,24:40] = (.75*np.log2(.001) + .25)
    red = np.stack([meter,0*u,0*u], axis=2)
    peak = u*8
    shoulder = np.maximum(peak-.65,0)
    tonemap = rgb(np.minimum(peak, 1-.35**2/(.35+shoulder)))*[1,.5,.25]
    viewport = np.stack([(x==31)/6, (x>=32)*.5, 0*u], axis=2)
    fog = np.stack([1-np.clip((u-.125)*2,0,.75)**2, np.clip(2*v-1,0,1),
                    np.clip((.8-u)/.7,0,1)**4], axis=2)
    return dict(point=point_source(u,v), point_move=point_source(u-2/64,v),
                meter=red, adapt=np.stack([0*u+.5+.5*np.exp(-.3),0*u,0*u],axis=2),
                tonemap=tonemap, viewport=viewport, fog=fog,
                point_off=rgb(0*u), brdf=brdf, particle=np.stack([fade,1-fade,t], axis=2),
                refraction=refract, shadow=rgb(shadow), smaa=rgb(coverage), smaa_base=rgb(binary),
                bloom=rgb(bloom), bloom_base=rgb(0*u), bloom_x=rgb(blurred), bloom_xy=rgb(vertical))


def evaluate(out, flip=False):
    refs = references()
    results = []
    frames = {}
    for name, expected in refs.items():
        if name == 'smaa_base':
            continue
        rgba = read(out, name)
        actual = frames[name] = rgba[..., :3]
        baseline = None
        if name == 'smaa':
            baseline = refs['smaa_base']
        elif name == 'shadow':
            baseline = rgb(rgba[..., 3])
        elif name == 'bloom':
            baseline = read(out, 'bloom_base')[..., :3]
        metrics = compare(expected, actual, baseline, flip=flip and baseline is not None)
        # Approximate AA may differ at the silhouette but cannot touch the background.
        if name == 'smaa':
            y, x = np.indices((64,64))
            flat = np.abs(x+.5-10.2-.61*(y+.5)) > 2
            metrics['flat_error'] = float(np.max(np.abs(actual[flat]-expected[flat])))
            metrics['edge_mae'] = float(np.mean(np.abs(actual[~flat]-expected[~flat])))
            passed = (metrics['mae_gain_pct'] >= 20 and metrics['flat_error'] < 1e-5
                      and metrics['ssim_gain'] > 0 and metrics['max_error'] <= .51
                      and metrics['edge_mae'] < .05)
            for stage in ('smaa_edges', 'smaa_weights'):
                values = read(out, stage)
                metrics[stage+'_active'] = int(np.count_nonzero(values))
                passed &= metrics[stage+'_active'] > 0
        else:
            limit = .0004 if name in ('bloom_x','bloom_xy','brdf') else .00001
            metrics['limit'] = limit
            passed = metrics['max_error'] <= limit
            if name == 'tonemap':
                metrics['alpha_error'] = float(np.max(np.abs(rgba[...,3]-.375)))
                passed &= metrics['alpha_error'] <= limit
            if baseline is not None:
                passed &= metrics['mae_gain'] > 0
            if name == 'refraction':
                metrics['foreground_leak'] = float(np.max(np.abs(rgba[...,3])))
                passed &= metrics['foreground_leak'] == 0
        if flip and baseline is not None:
            passed &= metrics['flip_gain'] > 0
        results.append(dict(name=name, passed=bool(passed), metrics=metrics, image=name))
    sequence = ('point','point_move','point_off')
    motion = temporal(np.stack([refs[k] for k in sequence]),
                      np.stack([frames[k] for k in sequence]), shifts=[(2,0),(0,0)])
    results.append(dict(name='point_motion', metrics=motion,
                        passed=motion['flicker_max'] < 1e-5 and motion['residual_max'] < 1e-5))
    return results
