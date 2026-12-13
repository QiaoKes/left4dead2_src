#pragma once

namespace DX11
{
enum class Stage { Scene, Shadow, Post, Other };
void StartGpuTiming();
void BeginGpuTiming();
void GpuStage( Stage stage );
void EndGpuTiming();
void ReleaseGpuTiming();
}
