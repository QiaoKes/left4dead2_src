#pragma once

#include <emmintrin.h>
#include "mathlib/vector.h"

namespace BoneFrame
{
// Match mathlib's left-to-right scalar reduction. Pairwise sums or an
// approximate reciprocal can change the shortest-arc choice or pose bits.
inline __m128 SquaredLength4(__m128 value)
{
    const __m128 v = _mm_mul_ps(value, value);
    const __m128 xy = _mm_add_ss(v, _mm_shuffle_ps(v, v, _MM_SHUFFLE(1,1,1,1)));
    const __m128 xyz = _mm_add_ss(xy, _mm_movehl_ps(v, v));
    return _mm_add_ss(xyz, _mm_shuffle_ps(v, v, _MM_SHUFFLE(3,3,3,3)));
}

// QuaternionBlend in the frame decoder, including zero-length handling
// and in-place updates. Both input quaternions may be unaligned.
inline void BlendRotation(const Quaternion &first, const Quaternion &second, float t, Quaternion &out)
{
    const __m128 a = _mm_loadu_ps(&first.x);
    const __m128 b = _mm_loadu_ps(&second.x);
    const __m128 diff = SquaredLength4(_mm_sub_ps(a, b));
    const __m128 sum = SquaredLength4(_mm_add_ps(a, b));
    const __m128 flip = _mm_cmpgt_ss(diff, sum);
    const __m128 sign = _mm_and_ps(_mm_shuffle_ps(flip, flip, 0), _mm_set1_ps(-0.0f));
    const __m128 aligned = _mm_xor_ps(b, sign);
    __m128 result = _mm_add_ps(_mm_mul_ps(_mm_set1_ps(1.0f - t), a),
                               _mm_mul_ps(_mm_set1_ps(t), aligned));
    const __m128 radius = SquaredLength4(result);
    if (_mm_cvtss_f32(radius) != 0.0f)
    {
        const __m128 inverse = _mm_div_ss(_mm_set_ss(1.0f), _mm_sqrt_ss(radius));
        result = _mm_mul_ps(result, _mm_shuffle_ps(inverse, inverse, 0));
    }
    _mm_storeu_ps(&out.x, result);
}
}
