#pragma once

struct ID3D11Device;
struct ID3D11DeviceContext;

namespace DX11
{
// Immediate context only. The caller binds the base texture and sampler at t0/s0,
// and an sRGB render target. Positions are row vectors, tint is linear RGBA.
struct UnlitDraw;
bool BindUnlit( ID3D11Device *device, ID3D11DeviceContext *context, const UnlitDraw &draw );
void ReleaseShaders();
}
