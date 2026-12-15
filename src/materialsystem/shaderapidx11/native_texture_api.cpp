#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include "native_textures.h"
#include "native_device.h"
#include "native_device_base.h"

namespace DX11
{
ImageFormat NativeDeviceBase::GetNearestSupportedFormat( ImageFormat format, bool filter ) const
{
    return Textures().Formats().Nearest( format, { false, false, filter } );
}

ImageFormat NativeDeviceBase::GetNearestRenderTargetFormat( ImageFormat format ) const
{
    return Textures().Formats().Nearest( format, { false, true, false } );
}

int NativeDeviceBase::CreateTexture( int width, int height, int depth, ImageFormat format, int levels, int copies,
                                     int flags, const char *name, const char *group )
{
    int handle = INVALID_SHADERAPI_TEXTURE_HANDLE;
    CreateTextures( &handle, 1, width, height, depth, format, levels, copies, flags, name, group );
    return handle;
}

void NativeDeviceBase::CreateTextures( int *handles, int count, int width, int height, int depth, ImageFormat format,
                                       int levels, int copies, int flags, const char *name, const char *group )
{
    if ( !handles || count <= 0 ) return;
    std::span<int> frames( handles, size_t( count ) );
    if ( !Ready() )
    {
        std::fill( frames.begin(), frames.end(), INVALID_SHADERAPI_TEXTURE_HANDLE );
        Warning( "DX11: texture creation requires a valid device.\n" );
        return;
    }
    const HRESULT hr = Textures().CreateFrames( Device(), frames, width, height, depth, format,
                                                levels, copies, flags, name, group );
    if ( FAILED( hr ) ) Warning( "DX11: CreateTextures %s (%dx%dx%d format %d flags 0x%x) failed 0x%08lX.\n",
        name ? name : "", width, height, depth, int( format ), flags, static_cast<unsigned long>( hr ) );
}

int NativeDeviceBase::CreateDepthTexture( ImageFormat color, int width, int height, const char *name, bool sampleable )
{
    int handle = INVALID_SHADERAPI_TEXTURE_HANDLE;
    const HRESULT hr = Ready() ? Textures().CreatePairedDepth( Device(), handle, color, width, height, name, sampleable )
                               : E_UNEXPECTED;
    if ( FAILED( hr ) ) Warning( "DX11: CreateDepthTexture %s (%dx%d) failed 0x%08lX.\n",
        name ? name : "", width, height, static_cast<unsigned long>( hr ) );
    return handle;
}

bool NativeDeviceBase::IsTexture( int handle )
{
    // CTexture::FreeShaderAPITextures still queries old handles while deactivated.
    return Textures().Describe( handle ) != nullptr;
}

void NativeDeviceBase::DeleteTexture( int handle )
{
    if ( !IsTexture( handle ) ) return;
    const HRESULT hr = Textures().Destroy( Context(), handle );
    if ( FAILED( hr ) ) Warning( "DX11: DeleteTexture %d failed 0x%08lX.\n", handle, static_cast<unsigned long>( hr ) );
    else
    {
        RenderContext().UnbindTexture( handle );
        Pipeline().textures.erase( handle );
        if ( m_fullScreen == handle ) m_fullScreen = INVALID_SHADERAPI_TEXTURE_HANDLE;
    }
}

void NativeDeviceBase::ModifyTexture( int handle )
{
    const HRESULT hr = Textures().Modify( handle );
    if ( FAILED( hr ) ) Warning( "DX11: ModifyTexture %d failed 0x%08lX.\n", handle, static_cast<unsigned long>( hr ) );
}

void *NativeDeviceBase::LockTex( int handle )
{
    void *pixels = nullptr;
    const HRESULT hr = Textures().LockSystem( handle, pixels );
    if ( FAILED( hr ) ) Warning( "DX11: LockTex %d failed 0x%08lX.\n", handle, hr );
    return pixels;
}

void NativeDeviceBase::UnlockTex( int handle )
{
    const HRESULT hr = Textures().UnlockSystem( handle );
    if ( FAILED( hr ) ) Warning( "DX11: UnlockTex %d failed 0x%08lX.\n", handle, hr );
}

void NativeDeviceBase::UpdateTexture( int x, int y, int w, int h, int dst, int src )
{
    const HRESULT hr = Textures().UpdateSurface( Context(), dst, src, x, y, w, h );
    if ( FAILED( hr ) ) Warning( "DX11: UpdateTexture %d -> %d failed 0x%08lX.\n", src, dst, hr );
}

void NativeDeviceBase::TexImage2D( int level, int cubeFace, ImageFormat, int zOffset, int width, int height,
                                   ImageFormat srcFormat, bool, void *imageData )
{
    TextureUpload upload;
    if ( !MakeTextureUpload( upload, level, cubeFace, 0, 0, zOffset, width, height, srcFormat, 0, imageData ) )
    {
        Warning( "DX11: invalid texture upload dimensions, format or stride.\n" );
        return;
    }
    const HRESULT hr = Textures().UploadModified( Context(), upload );
    if ( FAILED( hr ) ) Warning( "DX11: TexImage2D failed 0x%08lX.\n", static_cast<unsigned long>( hr ) );
}

void NativeDeviceBase::TexSubImage2D( int level, int cubeFace, int xOffset, int yOffset, int zOffset,
                                      int width, int height, ImageFormat srcFormat, int srcStride, bool, void *imageData )
{
    TextureUpload upload;
    if ( !MakeTextureUpload( upload, level, cubeFace, xOffset, yOffset, zOffset, width, height, srcFormat, srcStride, imageData ) )
    {
        Warning( "DX11: invalid texture upload dimensions, format or stride.\n" );
        return;
    }
    const HRESULT hr = Textures().UploadModified( Context(), upload );
    if ( FAILED( hr ) ) Warning( "DX11: TexSubImage2D failed 0x%08lX.\n", static_cast<unsigned long>( hr ) );
}

bool NativeDeviceBase::TexLock( int level, int face, int x, int y, int width, int height, CPixelWriter &writer )
{
    if ( level < 0 || x < 0 || y < 0 || width <= 0 || height <= 0 ) return false;
    return Textures().LockModified( Context(), level, face, x, y, width, height, writer ) == S_OK;
}

void NativeDeviceBase::TexUnlock()
{
    const HRESULT hr = Textures().Unlock( Context() );
    if ( FAILED( hr ) ) Warning( "DX11: TexUnlock failed 0x%08lX.\n", static_cast<unsigned long>( hr ) );
}
}
