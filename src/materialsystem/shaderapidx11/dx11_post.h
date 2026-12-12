#pragma once

struct ID3D11RenderTargetView;

namespace DX11
{
// The scene is linear FP16. Only the swap-chain RTV performs sRGB encoding.
bool CreatePost( int width, int height );
void ReleasePost();
ID3D11RenderTargetView *SceneTarget();

// Resolve once, before the HUD. For previews and menus, effects=false copies
// the scene unmodified. The caller rebinds the output with its depth view.
bool ResolvePost( ID3D11RenderTargetView *srgbOutput, bool effects,
                  float bloomScale = 1.f, float exposureScale = 1.f );
}
