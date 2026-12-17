// 491f7e1 common_ps_fxc.h TextureCombine. Modes 5/6 operate after
// lighting and mode 10 operates on directional lightmap weights.
float4 CombineDetail(float4 base, float4 detail, float factor)
{
#if MODEL_PHONG && defined(OFFLINE_COMBOS)
    if (PHONG_DETAIL_MODE == 0) base.rgb *= lerp(1.0f, 2.0f * detail.rgb, factor);
    else if (PHONG_DETAIL_MODE == 1) base.rgb += factor * detail.rgb;
    else if (PHONG_DETAIL_MODE == 2) base.rgb = lerp(base.rgb, detail.rgb, factor * detail.a);
    else if (PHONG_DETAIL_MODE == 3) base = lerp(base, detail, factor);
    else if (PHONG_DETAIL_MODE == 4)
    {
        base.rgb = lerp(base.rgb, detail.rgb, factor * (1.0f - base.a));
        base.a = detail.a;
    }
#elif DETAIL_BLEND_MODE == 0
    base.rgb *= lerp(1.0f, 2.0f * detail.rgb, factor);
#elif DETAIL_BLEND_MODE == 1
    base.rgb += factor * detail.rgb;
#elif DETAIL_BLEND_MODE == 2
    base.rgb = lerp(base.rgb, detail.rgb, factor * detail.a);
#elif DETAIL_BLEND_MODE == 3
    base = lerp(base, detail, factor);
#elif DETAIL_BLEND_MODE == 4
    base.rgb = lerp(base.rgb, detail.rgb, factor * (1.0f - base.a));
    base.a = detail.a;
#elif DETAIL_BLEND_MODE == 7
    base.rgb *= lerp(1.0f, 2.0f * lerp(detail.r, detail.a, base.a), factor);
#elif DETAIL_BLEND_MODE == 8
    base = lerp(base, base * detail, factor);
#elif DETAIL_BLEND_MODE == 9
    base.a = lerp(base.a, base.a * detail.a, factor);
#elif DETAIL_BLEND_MODE == 11
    base.rgb *= dot(detail.rgb, float3(2, 2, 2) / 3.0f);
#endif
    return base;
}
