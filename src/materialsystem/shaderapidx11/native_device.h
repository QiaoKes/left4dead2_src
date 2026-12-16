#pragma once

// Keep Windows SDK types out of the Source shader interfaces.
struct ShaderDeviceInfo_t;
struct ID3D11RenderTargetView;
struct ID3D11DepthStencilView;
struct ID3D11Device;
struct ID3D11DeviceContext;
namespace DX11
{
struct FormatSupport;
struct AdapterInfo
{
    char name[512];
    unsigned vendorId, deviceId, subSysId, revision;
    unsigned long long videoMemory, driverVersion;
};

int AdapterCount();
bool DesktopSize( int index, int &width, int &height );
bool ProbeAdapter( int index, AdapterInfo &out, FormatSupport &formats );
bool AdapterSupportsSamples( int index, int samples );
void ReleaseAdapters();
bool GetDisplayName( int index, wchar_t *name, int count );

// A negative adapter selects the GPU driving the window's nearest monitor.
bool Init( void *hwnd, int adapter, const ShaderDeviceInfo_t &mode );
bool Resize( const ShaderDeviceInfo_t &mode );
void SetGamma( float gamma, float minimum, float maximum, float exponent, bool tv );
bool Ready();
bool DeviceFailed();
// Borrowed on the render thread only. Invalidated by Shutdown / Init.
ID3D11Device *Device();
ID3D11DeviceContext *Context();
class DynamicMeshBuffers;
DynamicMeshBuffers &MeshBuffers();
class TextureStore;
TextureStore &Textures();
int CurrentAdapter();
int Width();
int Height();
void DrainFrameSync();
bool RestoreDefaultTargetsAndSync();
void ReleaseInternalTargets( bool managed );
class NativeDeviceBase;
bool ForceHardwareSync( NativeDeviceBase &api );
bool Present();
void Shutdown();
// Borrowed views also expire on resize. Never cache them across a flip.
ID3D11RenderTargetView *BackBuffer( bool srgb = false );
ID3D11DepthStencilView *DepthBuffer();
}
