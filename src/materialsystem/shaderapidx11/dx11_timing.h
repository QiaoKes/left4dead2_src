#pragma once

namespace DX11
{
enum class Stage { Scene, Shadow, Post, Other, Gtao, Ssgi, Ssr, Composite, Count };
void StartGpuTiming();
void BeginGpuTiming();
void GpuStage( Stage stage );
void EndGpuTiming();
void ReleaseGpuTiming();
}
