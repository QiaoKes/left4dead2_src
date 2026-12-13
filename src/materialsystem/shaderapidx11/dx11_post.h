#pragma once

struct ID3D11RenderTargetView;
struct ID3D11ShaderResourceView;
struct ID3D11Texture3D;

namespace DX11
{
class Texture;
// Procedural correction textures are supplied one BGRX8 slice at a time.
struct ColorVolume
{
    ID3D11Texture3D *texture = nullptr;
    ID3D11ShaderResourceView *view = nullptr;
    unsigned slices = 0;
    ColorVolume() = default;
    ColorVolume( const ColorVolume & ) = delete;
    ColorVolume &operator=( const ColorVolume & ) = delete;
    ~ColorVolume();
    bool Upload( int z, const void *pixels, int pitch, bool bgra );
};

struct PostParams
{
    float weights[4]{};
    float fade[4]{};
    float desaturation = 0, modulate = 0, fadeBlack = 0;
    float contrast[4]{}; // center and edge strength, vignette start and end
    float blurredVignette = 0, topVignette = 0, grain = 0;
    const Texture *vignette = nullptr, *noise = nullptr;
    const Texture *vomit = nullptr;
    float vomitColor1[4]{ 1, 1, 0, 0 }, vomitColor2[4]{ 0, 1, 0, 0 };
    ID3D11ShaderResourceView *lookups[4]{};
};
void SetMotionBlur( const float *motion, const float *viewport, float maxBlur );
void SetPostParams( const PostParams &params );
void SetExposure( float scale );
struct PixelQuery;
PixelQuery *CreatePixelQuery();
void DestroyPixelQuery( PixelQuery *query );
void BeginPixelQuery( PixelQuery *query );
bool BeginProxyPixels();
void EndPixelQuery( PixelQuery *query );
int QueryPixels( PixelQuery *query, bool flush );
void MeasureLuminance( float low, float high, float centerWidth, float centerHeight );

// The scene is linear FP16. Only the swap-chain RTV performs sRGB encoding.
bool CreatePost( int width, int height );
void ReleasePost();
ID3D11RenderTargetView *SceneTarget();

// Resolve once, before the HUD. For previews and menus, effects=false copies
// the scene unmodified. The caller rebinds the output with its depth view.
bool ResolvePost( ID3D11RenderTargetView *srgbOutput, bool effects,
                  float bloomScale = 1.f, float exposureScale = 1.f );
}
