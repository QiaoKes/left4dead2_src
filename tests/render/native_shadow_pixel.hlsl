// Offline WARP probe. The occluder and receiver use different viewport
// widths; SV_Position indexes four analytically chosen receiver locations.
float4 ShadowVS(uint id : SV_VertexID) : SV_Position
{
    float2 uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2, -2) + float2(-1, 1), 0.25f, 1);
}

#ifdef FLASHLIGHTDEPTHFILTERMODE
#define FLASHLIGHTSHADOWS 1
#define FLASH_DEPTH t7
#define FLASH_DEPTH_SAMPLER s7
#define FLASH_NOISE t5
#define FLASH_NOISE_SAMPLER s5
cbuffer SourceConstants : register(b0) { float4 c[32]; };
#include "../../src/materialsystem/shaderapidx11/sm5/flash_shadow.hlsli"

float ShadowPS(float4 pixel : SV_Position) : SV_Target0
{
    float4 texels = float4(1.5f, 3.75f, 4.25f, 6.5f);
    float4 projected = float4((texels[(uint)pixel.x] + c[0].x) / 8, 0.5f, c[0].y, 1);
    return FilterShadow(projected * c[0].w, pixel.xy, c[0].z);
}
#endif
