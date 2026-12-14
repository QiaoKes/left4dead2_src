"""Evaluate scene-space production draws in linear float, before tone mapping."""
from pathlib import Path

import numpy as np

if __package__:
    from .lab_quality import temporal
else:
    from lab_quality import temporal


def _read(out, name):
    path = out / (name + ".rgba")
    data = path.read_bytes()
    if len(data) != 64 * 64 * 16:
        raise ValueError(f"{name}: incomplete or oversized RGBA32F")
    image = np.frombuffer(data, dtype="<f4").reshape(64, 64, 4)
    if not np.isfinite(image).all():
        raise ValueError(f"{name}: non-finite pixel")
    return image.astype(np.float64)


def _result(name, image, passed, **metrics):
    if not all(np.isfinite(x) for x in metrics.values()):
        raise ValueError(f"{name}: non-finite metric")
    return dict(name=name, image=image, passed=bool(passed),
                metrics={key: float(value) for key, value in metrics.items()})


def _peak(values):
    return float(np.abs(values).max())


def _ao(open_plane, contact):
    # At x=32 the depth drops by ten units. The near side must not be
    # occluded by the farther plane, and a uniform plane must stay open.
    near = contact[:, 32:, 0].mean()
    edge = (open_plane - contact)[:, 29:32, 0].mean()
    far = _peak((open_plane - contact)[:, :16, 0])
    combined = np.stack([open_plane, contact])
    neutral = _peak(combined[..., :3] - combined[..., :1])
    alpha = _peak(combined[..., 3] - 1)
    return _result("gtao_contact", "ao_contact",
                   open_plane[..., 0].min() > .95 and near > .95 and .12 < edge < .5
                   and far < .005 and combined.min() >= 0 and combined.max() <= 1.00001
                   and max(neutral, alpha) < 1e-5,
                   open_min=open_plane[..., 0].min(), foreground_mean=near,
                   contact_darkening=edge, remote_error=far, chroma_error=neutral, alpha_error=alpha)


def _history(lit, seed, history, moved, stable, cut, disoccluded, off, blocked):
    # The two paired inputs share a sampling phase. With 80% old energy
    # and full reuse the result must be .35 + .65*.8, even after resolve.
    rgb = lit[..., :3]
    energy = rgb[:, 22:32, 0].mean()
    ratio = _peak(rgb[..., 1:] - rgb[..., :1] * [.5, .25])
    leak = _peak(blocked[:, :29, :3])
    alpha = max(_peak(img[..., 3] - 1) for img in
                (lit, seed, history, moved, stable, cut, disoccluded, off, blocked))
    shift = np.abs(history[:, 22:32, 0] - moved[:, 22:32, 0]).mean()
    seed_error = _peak(seed[..., :3] - .8 * rgb)
    reuse_error = _peak(history[..., :3] - .87 * rgb)
    residual, cut_error = _peak(off[..., :3]), _peak(cut - lit)
    depth_error, repeat = _peak(disoccluded - lit), _peak(stable - lit)
    blocked_ratio = np.abs(blocked[..., :3]).sum() / max(1e-10, np.abs(rgb).sum())
    outside = _peak(rgb[:, 32:])
    return [
        _result("ssgi_transport", "gi_lit",
                .20 < energy < .65 and max(alpha, ratio, outside) < 1e-5
                and rgb.min() >= 0 and rgb.max() <= 1.00001,
                receiver_mean=energy, chroma_error=ratio, wrong_side=outside, alpha_error=alpha),
        _result("ssgi_occlusion", "gi_blocked", leak < .002 and blocked_ratio < .02,
                behind_wall_max=leak, blocked_energy_fraction=blocked_ratio),
        _result("ssgi_reprojection", "gi_moved",
                max(seed_error, reuse_error, repeat) < 1e-5 and .005 < shift < .15
                and moved[..., :3].min() >= 0 and moved[..., :3].max() <= 1.00001,
                seed_error=seed_error, reuse_error=reuse_error, static_error=repeat, shifted_delta=shift),
        _result("ssgi_rejection", "gi_off", max(residual, cut_error, depth_error) < 1e-5,
                light_off_max=residual, camera_cut_error=cut_error, disocclusion_error=depth_error),
    ]


def _sequence(raw, seq, lit):
    # A stationary scene with eight angular phases. The phase mean is a
    # temporal-consistency reference, not a physically exact GI solution.
    roi = np.zeros(raw.shape[:-1], bool)
    roi[:, :, 22:32] = True
    ref = np.broadcast_to(raw.mean(axis=0), raw.shape)
    control = temporal(ref, raw, valid=roi)
    actual = temporal(ref, seq, valid=roi)
    ratio = actual["flicker_mae"] / max(1e-10, control["flicker_mae"])
    drift = abs(seq[roi].mean() / max(1e-10, raw[roi].mean()) - 1)
    first = max(_peak(raw[0] - seq[0]), _peak(raw[0] - lit))
    outside = max(_peak(raw[:, :, 32:]), _peak(seq[:, :, 32:]))
    return _result("ssgi_temporal", "gi_seq7",
                   max(first, outside) < 1e-5 and control["flicker_mae"] > .001 and .05 < ratio < .9
                   and actual["flicker_p95"] < control["flicker_p95"] and drift < .08,
                   baseline_flicker_mae=control["flicker_mae"], flicker_ratio=ratio,
                   brightness_drift=drift, first_frame_error=first, wrong_side=outside, **actual)


def _expected_hits():
    # Directly intersect ideal reflected eye rays with the rectangular far
    # patch. Independent of the march, depth buffer and binary search.
    y, x = np.mgrid[:64, :64]
    p = np.stack((2*x-63, 63-2*y, np.full_like(x, -64)), axis=-1)
    normal = np.array([.634, 0., .366])
    normal /= np.linalg.norm(normal)
    ray = p - 2*(p @ normal)[..., None]*normal
    start = p + .08*normal
    distance = (-80-start[..., 2]) / ray[..., 2]
    hit = start + distance[..., None]*ray
    return ((x < 32) & (distance > 0) & (p @ normal < 0) & (hit[..., 0] >= 0)
            & (hit[..., 0] < 80) & (np.abs(hit[..., 1]) < 80))


def _reflection(hit, miss, rough, base, final):
    expected = _expected_hits()
    observed = hit[..., 0] > 0
    wrong = np.count_nonzero(expected != observed)
    radiance = _peak(hit[..., :3] - expected[..., None] * [1, .5, .25])
    confidence = hit[..., 3]
    fallback = max(_peak(miss), _peak(rough))
    original = np.empty_like(base)
    original[:, :32] = [.25, .25, .25, .75]
    original[:, 32:] = [1, .5, .25, .75]
    before = _peak(base-original)
    original[:, :32, :3] += confidence[:, :32, None] * [.1875, .0625, 0]
    after = _peak(final-original)
    return [
        _result("ssr_intersection", "ssr_hit",
                wrong == 0 and radiance < 1e-5 and fallback < 1e-5
                and confidence.min() >= 0 and confidence.max() <= 1.00001
                and confidence[expected].mean() > .7 and _peak(confidence[~expected]) < 1e-5,
                hit_count=observed.sum(), wrong_pixels=wrong, radiance_error=radiance,
                confidence_mean=confidence[expected].mean(), fallback_error=fallback),
        _result("scene_composite", "composite_final", max(before, after) < 1e-5,
                disabled_error=before, replacement_error=after),
    ]


def evaluate(out: Path):
    def read(name):
        return _read(out, name)

    results = [_ao(read("ao_open"), read("ao_contact"))]
    results.extend(_history(*(read("gi_" + name) for name in (
        "lit", "seed", "history", "moved", "stable", "cut", "disoccluded", "off", "blocked"))))
    raw, seq = (np.stack([read(f"gi_{prefix}{i}")[..., :3] for i in range(8)])
                for prefix in ("raw", "seq"))
    results.append(_sequence(raw, seq, read("gi_lit")[..., :3]))
    results.extend(_reflection(*(read(name) for name in (
        "ssr_hit", "ssr_miss", "ssr_rough", "composite_base", "composite_final"))))
    return results
