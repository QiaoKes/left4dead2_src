"""Reference-based image and temporal metrics for linear RGB render targets.

Linear errors retain signed and overbright values. Perceptual metrics use
nonnegative radiance and fixed viewing assumptions for both sides of an A/B.
"""
from __future__ import annotations

import numpy as np


def _rgb(data, dimensions, shape=None):
    image = np.asarray(data)
    if image.ndim != dimensions or image.shape[-1] != 3 or not all(image.shape):
        raise ValueError("Expected nonempty linear RGB data")
    if shape is not None and image.shape != shape:
        raise ValueError("Reference and candidate shapes differ")
    if image.dtype.kind != 'f' or not np.isfinite(image).all():
        raise ValueError("Expected finite floating-point pixels")
    return image.astype(np.float64, copy=False)


def _luma(rgb):
    y = np.maximum(rgb, 0) @ np.array([.2126, .7152, .0722])
    return y / (1 + y)


def _local_mean(image):
    # 11x11 Gaussian, standard deviation 1.5. Reflected boundaries retain
    # screen edges and allow even a one-pixel test region to be evaluated.
    kernel = np.exp(-0.5 * (np.arange(-5, 6) / 1.5) ** 2)
    kernel /= kernel.sum()
    for axis in (0, 1):
        padding = [(0, 0), (0, 0)]
        padding[axis] = (5, 5)
        padded = np.pad(image, padding, mode='reflect')
        image = np.lib.stride_tricks.sliding_window_view(padded, 11, axis=axis) @ kernel
    return image


def _ssim(x, y):
    mx, my = _local_mean(x), _local_mean(y)
    vx = np.maximum(0, _local_mean(x*x) - mx*mx)
    vy = np.maximum(0, _local_mean(y*y) - my*my)
    cov = _local_mean(x*y) - mx*my
    a = (2*mx*my + .01**2) / (mx*mx + my*my + .01**2)
    b = (2*cov + .03**2) / (vx + vy + .03**2)
    return float(np.clip(a*b, -1, 1).mean())


def _flip(reference, actual):
    try:
        import flip_evaluator
    except ImportError as exc:
        raise RuntimeError("HDR-FLIP requires flip-evaluator==1.7 on PYTHONPATH") from exc
    # No automatic exposure selection. A black reference or sparse highlights
    # must not change the evaluation settings from case to case.
    images = [np.ascontiguousarray(np.maximum(im, 0), dtype=np.float32)
              for im in (reference, actual)]
    if not all(np.isfinite(image).all() for image in images):
        raise ValueError("HDR-FLIP input outside float32 range")
    error, _, _ = flip_evaluator.evaluate(
        *images, "HDR", applyMagma=False, computeMeanError=False,
        parameters={"ppd": 67.0, "startExposure": -4.0, "stopExposure": 2.0,
                    "numExposures": 7, "tonemapper": "ACES"})
    if error.shape != (*reference.shape[:2], 1) or not np.isfinite(error).all():
        raise ValueError("Invalid HDR-FLIP error map")
    return dict(flip_mean=float(error.mean(dtype=np.float64)), flip_max=float(error.max()))


def compare(reference, actual, baseline=None, *, flip=False):
    """Return a flat report for HxWx3 images. Positive gains mean improvement.

    MAE/RMSE average all channels. P95 uses the largest channel error at each
    pixel. SSIM is on Reinhard-compressed Rec.709 luminance, range [0, 1].
    """
    ref = _rgb(reference, 3)
    luma = _luma(ref)

    def score(rgb):
        image = _rgb(rgb, 3, ref.shape)
        error = np.abs(ref - image)
        result = dict(mae=float(error.mean()), rmse=float(np.sqrt(np.mean(error**2))),
                      max_error=float(error.max()), p95_error=float(np.percentile(error.max(axis=2), 95)),
                      ssim=_ssim(luma, _luma(image)))
        if flip:
            result.update(_flip(ref, image))
        return result

    result = score(actual)
    if baseline is not None:
        previous = score(baseline)
        result.update({'baseline_' + k: v for k, v in previous.items()})
        result['mae_gain'] = previous['mae'] - result['mae']
        if previous['mae'] > 0:
            result['mae_gain_pct'] = 100 * result['mae_gain'] / previous['mae']
        result['ssim_gain'] = result['ssim'] - previous['ssim']
        if flip:
            result['flip_gain'] = previous['flip_mean'] - result['flip_mean']
    if not all(np.isfinite(v) for v in result.values()):
        raise ValueError("Image metric overflow")
    return result


def temporal(reference, actual, shifts=None, valid=None):
    """Measure residual and frame-to-frame instability against a TxHxWx3 oracle.

    Each shift is an integer (dx, dy) mapping previous to current pixel.
    Nonoverlap and invalid pixels are excluded from flicker, never wrapped.
    Pass a TxHxW boolean visibility mask for occlusions or an ROI. Compare
    signed errors so a legitimate change of lighting is not called flicker.
    """
    ref = _rgb(reference, 4)
    error = _rgb(actual, 4, ref.shape) - ref
    count, h, w, _ = ref.shape
    if count < 2:
        raise ValueError("Temporal comparison requires at least two frames")
    if shifts is None:
        shifts = np.zeros((count-1, 2), dtype=int)
    shifts = np.asarray(shifts)
    if shifts.shape != (count-1, 2) or shifts.dtype.kind not in 'iu':
        raise ValueError("Expected one integer (dx, dy) per frame pair")
    visible = np.ones(ref.shape[:-1], bool) if valid is None else np.asarray(valid)
    if visible.shape != ref.shape[:-1] or visible.dtype.kind != 'b':
        raise ValueError("Expected TxHxW boolean visibility mask")
    changes = []
    for i, (dx, dy) in enumerate(shifts.tolist()):
        if abs(dx) >= w or abs(dy) >= h:
            raise ValueError("Motion leaves no overlap")
        prev = (i, slice(max(0, -dy), min(h, h-dy)), slice(max(0, -dx), min(w, w-dx)))
        curr = (i+1, slice(max(0, dy), min(h, h+dy)), slice(max(0, dx), min(w, w+dx)))
        overlap = visible[prev] & visible[curr]
        if not overlap.any():
            raise ValueError(f"No valid pixels between frames {i} and {i+1}")
        changes.append(np.abs(error[curr][overlap] - error[prev][overlap]))
    changes = np.concatenate(changes)
    residual = np.abs(error[visible])
    result = dict(residual_mae=float(residual.mean()), residual_max=float(residual.max()),
                  flicker_mae=float(changes.mean()), flicker_max=float(changes.max()),
                  flicker_p95=float(np.percentile(changes.max(axis=1), 95)),
                  valid_pairs=len(changes))
    if not all(np.isfinite(v) for v in result.values()):
        raise ValueError("Temporal metric overflow")
    return result
