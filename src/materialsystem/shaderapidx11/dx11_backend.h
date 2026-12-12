#pragma once

// Keep Windows SDK types out of the Source shader interfaces.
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
int CurrentAdapter();
int Width();
int Height();
void SetViewport( int x, int y, int width, int height, float minZ, float maxZ );
void Clear( bool color, bool depth, bool stencil, const float rgba[4],
            float depthValue = 1.0f, unsigned char stencilValue = 0 );
bool Present();
void Shutdown();
}
