// 491f7e1 depthwrite_vs20.fxc and vertexlit_and_unlit_generic_vs20.fxc
// supply the same wind field in different constant layouts.
#if TREESWAY && defined(VERTEX_STAGE)
#if DEPTH_TREE
#define g_flTime c[50].x
#define g_vWindDir c[50].yz
#define SWAY_CURVES c[51]
#define SWAY_DIMENSIONS c[52]
#define SWAY_SPEED c[53]
#define SWAY_RANGE c[57]
#else
#define g_flTime c[12].y
#define g_vWindDir c[12].zw
#define SWAY_CURVES c[51].yzwx
#define SWAY_DIMENSIONS c[14]
#define SWAY_SPEED c[15]
#define SWAY_RANGE c[52]
#endif
#define g_flScrumbleFalloffCurve SWAY_CURVES.x
#define g_flSwayFalloffCurve SWAY_CURVES.y
#define g_flScrumbleSpeed SWAY_CURVES.z
#define g_flFastSwaySpeedScale SWAY_CURVES.w
#define g_flHeight SWAY_DIMENSIONS.x
#define g_flStartHeight SWAY_DIMENSIONS.y
#define g_flRadius SWAY_DIMENSIONS.z
#define g_flStartRadius SWAY_DIMENSIONS.w
#define g_flSwaySpeed SWAY_SPEED.x
#define g_flSwayIntensity SWAY_SPEED.y
#define g_flScrumbleWaveCount SWAY_SPEED.z
#define g_flScrumbleIntensity SWAY_SPEED.w
#define g_flWindSpeedLerpStart SWAY_RANGE.x
#define g_flWindSpeedLerpEnd SWAY_RANGE.y
static const float4x3 cModel[1] = { transpose(float3x4(c[58], c[59], c[60])) };
#include "../../stdshaders/tree_sway.h"

float3 SwayPosition(VertexInput input, BoneRows rows)
{
    // ApplyMorph runs before ComputeTreeSway and skinning in both paths.
    float3 position = input.position + input.flexPosition.xyz * c[13].x;
    float4 p = float4(ComputeTreeSway(position, g_flTime), 1);
    return float3(dot(p, rows.x), dot(p, rows.y), dot(p, rows.z));
}
#endif
