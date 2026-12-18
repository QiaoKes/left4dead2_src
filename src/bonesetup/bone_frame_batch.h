#pragma once

#include <cstdint>
#include <cstring>
#include <emmintrin.h>
#include "mathlib/vector.h"

namespace BoneFrame
{
// Sequence weights and the master-to-local map stay constant for all
// animation samples of a single CalcPoseSingle invocation.
template<int Capacity>
struct SequenceChannels
{
    struct Mapping { int master, local; };
    Mapping channels[Capacity];
    int count = -1;

    template<class Include>
    void Prepare(int bones, const int *local, const float *weights, Include include)
    {
        if (count >= 0)
            return;
        count = 0;
        for (int i = 0; i < bones; ++i)
            if (include(i) && local[i] >= 0 && weights[local[i]] > 0.0f)
                channels[count++] = {i, local[i]};
    }
};

template<class Include>
inline bool FourRotationChannels(const unsigned char *flags, const int *master, int remaining,
                                 int total, Include include)
{
    if (remaining < 4 || (flags[0] != 0x08 && flags[0] != 0x02))
        return false;
    std::uint32_t encodings;
    std::memcpy(&encodings, flags, sizeof(encodings));
    if ((encodings != 0x08080808u && encodings != 0x02020202u) ||
        master[0] < 0 || master[0] > total - 4)
        return false;
    for (int i = 0; i < 4; ++i)
        if (master[i] != master[0] + i || !include(master[i]))
            return false;
    return true;
}

// One lane per bone. Exactly 24 bytes are available at the end of a frame.
struct FourRotations { __m128 x, y, z, w; };

inline __m128 Pick(__m128 mask, __m128 yes, __m128 no)
{
    return _mm_or_ps(_mm_and_ps(mask, yes), _mm_andnot_ps(mask, no));
}

inline FourRotations ReadFour48(const unsigned char *p)
{
    auto read = [](const unsigned char *src) {
        std::uint32_t pair;
        std::uint16_t last;
        std::memcpy(&pair, src, 4);
        std::memcpy(&last, src + 4, 2);
        return _mm_insert_epi16(_mm_cvtsi32_si128(static_cast<int>(pair)), last, 2);
    };
    const __m128i ab = _mm_unpacklo_epi16(read(p), read(p + 6));
    const __m128i cd = _mm_unpacklo_epi16(read(p + 12), read(p + 18));
    const __m128i xy = _mm_unpacklo_epi32(ab, cd);
    const __m128i z0 = _mm_unpackhi_epi32(ab, cd);
    // Match Quaternion48::operator Quaternion. The original scale is a
    // double followed by conversion to float, not a rounded float multiplier.
    auto decode = [](__m128i v, int center) {
        v = _mm_sub_epi32(v, _mm_set1_epi32(center));
        const __m128d factor = _mm_set1_pd(1.0 / (center + 0.5));
        const __m128 lo = _mm_cvtpd_ps(_mm_mul_pd(_mm_cvtepi32_pd(v), factor));
        const __m128 hi = _mm_cvtpd_ps(_mm_mul_pd(_mm_cvtepi32_pd(_mm_srli_si128(v, 8)), factor));
        return _mm_movelh_ps(lo, hi);
    };
    const __m128i zero = _mm_setzero_si128();
    const __m128 x = decode(_mm_unpacklo_epi16(xy, zero), 32768);
    const __m128 y = decode(_mm_unpackhi_epi16(xy, zero), 32768);
    const __m128 z = decode(_mm_and_si128(_mm_unpacklo_epi16(z0, zero), _mm_set1_epi32(32767)), 16384);
    const __m128 xx = _mm_sub_ps(_mm_set1_ps(1.0f), _mm_mul_ps(x,x));
    const __m128 rem = _mm_sub_ps(_mm_sub_ps(xx, _mm_mul_ps(y,y)), _mm_mul_ps(z,z));
    const __m128 sign = _mm_and_ps(_mm_castsi128_ps(_mm_unpacklo_epi16(zero, z0)), _mm_set1_ps(-0.0f));
    return {x, y, z, _mm_xor_ps(_mm_sqrt_ps(rem), sign)};
}

inline __m128 LengthSquared(FourRotations q)
{
    const __m128 xy = _mm_add_ps(_mm_mul_ps(q.x,q.x), _mm_mul_ps(q.y,q.y));
    return _mm_add_ps(_mm_add_ps(xy, _mm_mul_ps(q.z,q.z)), _mm_mul_ps(q.w,q.w));
}

inline void StoreFour(FourRotations q, Quaternion *out)
{
    _MM_TRANSPOSE4_PS(q.x, q.y, q.z, q.w);
    _mm_storeu_ps(&out[0].x, q.x);
    _mm_storeu_ps(&out[1].x, q.y);
    _mm_storeu_ps(&out[2].x, q.z);
    _mm_storeu_ps(&out[3].x, q.w);
}

inline void BlendFour48(const unsigned char *first, const unsigned char *second, float t, Quaternion *out)
{
    const auto a = ReadFour48(first), b = ReadFour48(second);
    const __m128 diff = LengthSquared({_mm_sub_ps(a.x,b.x), _mm_sub_ps(a.y,b.y),
                                       _mm_sub_ps(a.z,b.z), _mm_sub_ps(a.w,b.w)});
    const __m128 sum = LengthSquared({_mm_add_ps(a.x,b.x), _mm_add_ps(a.y,b.y),
                                      _mm_add_ps(a.z,b.z), _mm_add_ps(a.w,b.w)});
    const __m128 sign = _mm_and_ps(_mm_cmpgt_ps(diff, sum), _mm_set1_ps(-0.0f));
    auto mix = [=](__m128 u, __m128 v) {
        return _mm_add_ps(_mm_mul_ps(_mm_set1_ps(1.0f - t), u),
                          _mm_mul_ps(_mm_set1_ps(t), _mm_xor_ps(v, sign)));
    };
    FourRotations q{mix(a.x,b.x), mix(a.y,b.y), mix(a.z,b.z), mix(a.w,b.w)};
    const __m128 radius = LengthSquared(q);
    const __m128 one = _mm_set1_ps(1.0f);
    const __m128 safe = Pick(_mm_cmpeq_ps(radius, _mm_setzero_ps()), one, radius);
    const __m128 inv = _mm_div_ps(one, _mm_sqrt_ps(safe));
    q.x = _mm_mul_ps(q.x, inv);
    q.y = _mm_mul_ps(q.y, inv);
    q.z = _mm_mul_ps(q.z, inv);
    q.w = _mm_mul_ps(q.w, inv);
    StoreFour(q, out);
}

// Virtual animations already initialized positions. Only the stream that
// supplied the four rotations advances, including when no interpolation occurs.
inline void ExtractFour48(unsigned char flags, unsigned char *&frame, unsigned char *&constant,
                          int stride, float t, Quaternion *out)
{
    if (flags == 0x02)
    {
        StoreFour(ReadFour48(constant), out);
        constant += 24;
        return;
    }
    if (t > 0.0f)
        BlendFour48(frame, frame + stride, t, out);
    else
        StoreFour(ReadFour48(frame), out);
    frame += 24;
}
}
