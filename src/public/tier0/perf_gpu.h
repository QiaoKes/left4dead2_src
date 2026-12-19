#pragma once

namespace PerfTrace
{
// Carried by IMatRenderContext::SetPIXMarker, so boundaries are consumed in
// the same order as the draws even when the material queue is enabled.
enum class GpuStage : unsigned
{
    Other, World, Models, Decals, Shadow, Water, Translucent, Particles, Viewmodel, Post, UI, Resolve, StaticProps, Reflection, Bloom, PostComposite, Flashlight, Count
};
inline constexpr char HostMarker[] = "PerfTrace.HostFrame";
inline constexpr char GpuMarker[] = "PerfTrace.GpuStage";
inline constexpr char FlashlightMarker[] = "PerfTrace.FlashlightMode";
}
