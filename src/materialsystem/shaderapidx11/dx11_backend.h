#pragma once

// Keep Windows SDK types out of the Source shader interfaces.
struct ID3D11Device;
struct ID3D11DeviceContext;
namespace DX11
{
struct AdapterInfo
{
    char name[128];
    unsigned vendorId, deviceId, subSysId, revision;
    unsigned long long videoMemory, driverVersion;
};

int AdapterCount();
bool GetAdapterInfo( int index, AdapterInfo &out );
bool GetDisplayName( int index, wchar_t *name, int count );

// A negative adapter selects the GPU driving the window's nearest monitor.
bool Init( void *hwnd, int adapter, int width, int height, bool vsync );
bool Resize( int width, int height );
bool Ready();
// Borrowed on the render thread only. Invalidated by Shutdown / Init.
ID3D11Device *Device();
ID3D11DeviceContext *Context();
enum class DepthMode { Disabled, ReadOnly, ReadWrite, Clear };
struct ClipRect { int left, top, right, bottom; };
struct Environment { float eye[4], color[4], range[4]; };
struct Stencil
{
    bool enabled;
    unsigned char fail, zFail, pass, compare, readMask, writeMask, reference;
};
void BindEnvironment( const Environment &env );
void SetStencil( Stencil state );
void MaskedClear( const float rgba[4], bool color, bool alpha, bool depth, const ClipRect *clip = nullptr );
bool BindState( bool translucent, DepthMode depth, const ClipRect *clip = nullptr, bool additive = false, bool modulate = false );
bool BindSceneCopy( unsigned slot );
bool BindDepthCopy( unsigned slot );
bool IsMainTarget();
bool FinishScene( bool effects, float bloomScale = 1.f );
class Texture;
enum class GlowPass { Downsample, Horizontal, Vertical, Composite };
bool DrawGlow( const Texture &source, GlowPass pass, float strength, float exponent );
void BindTarget( const Texture *color, const Texture *depth, bool useDepth );
int CurrentAdapter();
int Width();
int Height();
void SetViewport( int x, int y, int width, int height, float minZ, float maxZ );
void Clear( bool color, bool depth, bool stencil, const float rgba[4],
            float depthValue = 1.0f, unsigned char stencilValue = 0 );
bool ReadBackBGRA( unsigned char *pixels, unsigned pitch );
bool Present();
void Shutdown();
}
