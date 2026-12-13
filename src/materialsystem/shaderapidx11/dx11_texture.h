#pragma once

#include "bitmap/imageformat.h"

class IVTFTexture;
struct ID3D11Device;
struct ID3D11RenderTargetView;
struct ID3D11DepthStencilView;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;
struct ID3D11SamplerState;
struct D3D11_SUBRESOURCE_DATA;

namespace DX11
{
// A single 2D frame. No ownership of the source VTF or its pixel memory.
class Texture
{
public:
    Texture() = default;
    ~Texture() { Reset(); }
    Texture( const Texture & ) = delete;
    Texture &operator=( const Texture & ) = delete;

    bool Upload( ID3D11Device *device, IVTFTexture *vtf, bool srgb, int frame = 0 );
    void Bind( ID3D11DeviceContext *context, unsigned slot ) const;
    bool PrepareLinear() const;
    void BindLinear( ID3D11DeviceContext *context, unsigned slot ) const;
    void Reset();
    bool CreateTarget( ID3D11Device *device, int width, int height, ImageFormat format );
    bool CreateDepth( ID3D11Device *device, int width, int height );
    ID3D11RenderTargetView *Target() const { return m_target; }
    ID3D11DepthStencilView *Depth() const { return m_depth; }
    void BindDepth( ID3D11DeviceContext *context, unsigned slot ) const;
    bool IsCube() const { return m_cube; }
    int Levels() const { return m_levels; }

    // MaterialSystem supplies individual mip levels, then sets the sampler.
    bool CreateMutable( ID3D11Device *device, int width, int height, int levels,
                        ImageFormat format, bool srgb, int flags, bool cube = false );
    bool UpdateMip( ID3D11DeviceContext *context, int level, int x, int y, int width, int height,
                    ImageFormat format, const unsigned char *pixels, int pitch, int face = 0 );
    bool SetSampler( ID3D11Device *device, int flags );

    // Mutable single-level atlas for glyphs and lightmaps. Updates use the
    // same pixel format as CreateAtlas, with an explicit byte pitch.
    bool CreateAtlas( ID3D11Device *device, int width, int height, ImageFormat format, bool srgb );
    bool UpdateRegion( ID3D11DeviceContext *context, int x, int y, int width, int height,
                       const unsigned char *pixels, unsigned pitch );

private:
    bool Create( ID3D11Device *device, int width, int height, int levels, ImageFormat format,
                 bool srgb, int flags, const D3D11_SUBRESOURCE_DATA *data, bool cube = false );
    bool m_cube = false;
    ID3D11RenderTargetView *m_target = nullptr;
    ID3D11DepthStencilView *m_depth = nullptr;
    ID3D11ShaderResourceView *m_depthView = nullptr;
    ID3D11ShaderResourceView *m_view = nullptr;
    mutable ID3D11ShaderResourceView *m_linear = nullptr;
    mutable bool m_linearAttempted = false;
    ID3D11SamplerState *m_sampler = nullptr;
    int m_width = 0, m_height = 0, m_levels = 0;
    ImageFormat m_mutableFormat = IMAGE_FORMAT_UNKNOWN;
    int m_samplerFlags = 0;
};
}
