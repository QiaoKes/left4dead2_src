#pragma once
#include <d3d11.h>
#include <wrl/client.h>

namespace DX11
{
struct CopyRect
{
    int x, y, width, height;
};

// PC StretchRect operates on stored color values, independent of material state.
// Only immutable pipeline objects and an idle recording context survive a copy.
class TextureBlitter
{
public:
    HRESULT Copy( ID3D11DeviceContext *context, ID3D11Texture2D *source, DXGI_FORMAT sourceFormat,
                  ID3D11Texture2D *destination, DXGI_FORMAT destinationFormat,
                  const CopyRect *sourceRect, const CopyRect *destinationRect );
private:
    HRESULT Init( ID3D11Device *device );
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_commands;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_ps;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_sampler;
};
}
