#pragma once
#ifdef LAB_RENDERDOC_DLL
struct ID3D11Device;
namespace DX11
{
void LoadGpuCapture();
void BeginGpuCapture( ID3D11Device *, unsigned long long );
void EndGpuCapture( ID3D11Device *, unsigned long long );
}
#endif
