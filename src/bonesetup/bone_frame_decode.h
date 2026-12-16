#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <emmintrin.h>
#include "mathlib/vector.h"

namespace BoneFrame
{
// Masked bones still advance both streams. Preserve the decoder's flag
// precedence even for combinations with multiple encodings of one channel.
struct Stride
{
    unsigned char frame;
    unsigned char constant;
};

inline constexpr auto strides = [] {
    std::array<Stride, 256> sizes{};
    for (int f = 0; f < 256; ++f)
    {
        auto &s = sizes[f];
        if (f & (0x08 | 0x80)) s.frame = 6;
        else if (f & (0x02 | 0x40)) s.constant = 6;

        if (f & 0x04) s.frame += 6;
        else if (f & 0x01) s.constant += 6;
        else if (f & 0x10) s.frame += 12;
        else if (f & 0x20) s.constant += 12;
    }
    return sizes;
}();

// L4D2 Quaternion48S: three 15-bit components and the index/sign of
// the reconstructed component. Read exactly six bytes, even on the last bone.
inline Quaternion UnpackQuaternion48S(const unsigned char *data)
{
    std::uint32_t first;
    std::uint16_t last;
    std::memcpy(&first, data, 4);
    std::memcpy(&last, data + 4, 2);
    const __m128i words = _mm_insert_epi16(_mm_cvtsi32_si128(static_cast<int>(first)), last, 2);
    const __m128i values = _mm_and_si128(words, _mm_set1_epi16(0x7fff));
    const __m128i xyz = _mm_sub_epi32(_mm_unpacklo_epi16(values, _mm_setzero_si128()),
                                     _mm_set1_epi32(16384));
    const __m128 components = _mm_mul_ps(_mm_cvtepi32_ps(xyz), _mm_set1_ps(0.000043162983f));
    const __m128 squared = _mm_mul_ps(components, components);
    // Keep (x*x + y*y) + z*z, including the original clamping and signed zero.
    const __m128 xy = _mm_add_ss(squared, _mm_shuffle_ps(squared, squared, _MM_SHUFFLE(1,1,1,1)));
    const __m128 sum = _mm_add_ss(xy, _mm_movehl_ps(squared, squared));
    const __m128 rem = _mm_sub_ss(_mm_set_ss(1.0f), sum);
    const __m128 magnitude = _mm_sqrt_ss(_mm_max_ss(rem, _mm_setzero_ps()));
    const __m128 sign = _mm_castsi128_ps(_mm_cvtsi32_si128((last & 0x8000u) << 16));
    const __m128 w = _mm_xor_ps(magnitude, sign);
    const __m128 zw = _mm_unpacklo_ps(_mm_movehl_ps(components, components), w);
    __m128 packed = _mm_movelh_ps(components, zw);
    switch (((first >> 14) & 2) | (first >> 31))
    {
        case 1: packed = _mm_shuffle_ps(packed, packed, _MM_SHUFFLE(2,1,0,3)); break;
        case 2: packed = _mm_shuffle_ps(packed, packed, _MM_SHUFFLE(1,0,3,2)); break;
        case 3: packed = _mm_shuffle_ps(packed, packed, _MM_SHUFFLE(0,3,2,1)); break;
    }
    Quaternion q;
    _mm_storeu_ps(&q.x, packed);
    return q;
}
}
