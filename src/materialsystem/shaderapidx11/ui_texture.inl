// ShaderAPI handles are positive. Zero is invalid and negative values name
// the default render targets. Allocate GPU storage only when pixels arrive.
struct UITextureRecord
{
    DX11::Texture texture;
    DX11::Texture dynamicLight; // lazily allocated, dies with the owning atlas
    DX11::ColorVolume correction;
    int depth = 1;
    // CMatLightmaps can lock a whole page, then rewrite only selected faces.
    // Allocate a persistent shadow only for pages using CPixelWriter.
    CUtlVector<unsigned char> page;
    int width, height, levels, flags, samplerFlags;
    ImageFormat format;
    bool warned = false;
};
CUtlVector<UITextureRecord *> s_uiTextures;
CUtlVector<int> s_freeUIHandles;
ShaderAPITextureHandle_t s_modifyTexture = INVALID_SHADERAPI_TEXTURE_HANDLE;
struct LightmapLock
{
    ShaderAPITextureHandle_t handle;
    int x, y, width, height, pitch;
    unsigned char *pixels;
};
LightmapLock s_lightmapLock{};

UITextureRecord *UIRecord( ShaderAPITextureHandle_t handle )
{
    return handle > 0 && handle <= s_uiTextures.Count() ? s_uiTextures[handle - 1] : nullptr;
}

class DynamicLightmapTextures final : public IDynamicLightmap
{
public:
    void Update( int handle, int x, int y, int width, int height, const unsigned short *pixels ) override
    {
        auto *entry = UIRecord( handle );
        if ( !entry || !DX11::Ready() || !DynamicLightmap::Fits( entry->width, entry->height, x, y, width, height ) )
            return;
        auto &page = entry->dynamicLight;
        if ( !pixels && !page.Levels() ) return;
        constexpr int bytes = 8;
        CUtlVector<unsigned char> zeros;
        if ( !page.Levels() )
        {
            if ( entry->width > INT_MAX / bytes / entry->height ||
                 !page.CreateAtlas( DX11::Device(), entry->width, entry->height, IMAGE_FORMAT_RGBA16161616, false ) )
                return;
            zeros.SetCount( entry->width * entry->height * bytes );
            V_memset( zeros.Base(), 0, zeros.Count() );
            if ( !page.UpdateRegion( DX11::Context(), 0, 0, entry->width, entry->height, zeros.Base(), entry->width * bytes ) )
            {
                page.Reset();
                return;
            }
        }
        if ( !pixels )
        {
            zeros.SetCount( width * height * bytes );
            V_memset( zeros.Base(), 0, zeros.Count() );
        }
        const auto *data = pixels ? reinterpret_cast<const unsigned char *>( pixels ) : zeros.Base();
        if ( !page.UpdateRegion( DX11::Context(), x, y, width, height, data, width * bytes ) )
        {
            page.Reset();
            return;
        }
        static bool reported[2]{};
        const int lit = pixels != nullptr;
        if ( !reported[lit] && CommandLine()->FindParm( "-dx11stats" ) )
        {
            Msg( "DX11_WORLD_DYNAMIC lit=%d page=%dx%d region=%dx%d\n", lit, entry->width, entry->height, width, height );
            reported[lit] = true;
        }
    }
};
DynamicLightmapTextures s_dynamicLightmaps;

DX11::Texture *UITexture( ShaderAPITextureHandle_t handle )
{
    auto *entry = UIRecord( handle );
    if ( !entry || !entry->texture.Levels() || !entry->texture.SetSampler( DX11::Device(), entry->samplerFlags ) )
        return nullptr;
    return &entry->texture;
}

void UIReleaseTextures()
{
    s_lightmapLock = {};
    s_modifyTexture = INVALID_SHADERAPI_TEXTURE_HANDLE;
    s_uiTextures.PurgeAndDeleteElements();
    s_freeUIHandles.Purge();
}

bool LockLightmapPage( int x, int y, int width, int height, CPixelWriter &writer )
{
    auto *entry = UIRecord( s_modifyTexture );
    if ( s_lightmapLock.handle || !entry || !DX11::Ready() || entry->levels != 1 ||
         ( entry->flags & ( TEXTURE_CREATE_CUBEMAP | TEXTURE_CREATE_DEPTHBUFFER | TEXTURE_CREATE_RENDERTARGET ) ) ||
         x < 0 || y < 0 || width <= 0 || height <= 0 || x > entry->width - width || y > entry->height - height )
        return false;
    if ( entry->format != IMAGE_FORMAT_RGBA8888 && entry->format != IMAGE_FORMAT_RGBA16161616 &&
         entry->format != IMAGE_FORMAT_RGBA16161616F )
        return false;
    const int bpp = ImageLoader::SizeInBytes( entry->format );
    // CPixelWriter stores its stride in an unsigned short.
    if ( entry->width > USHRT_MAX / bpp || entry->height > INT_MAX / ( entry->width * bpp ) )
        return false;
    const int pitch = entry->width * bpp;
    if ( !entry->page.Count() )
    {
        entry->samplerFlags |= TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT;
        if ( !entry->texture.CreateMutable( DX11::Device(), entry->width, entry->height, 1, entry->format,
                                            ( entry->flags & TEXTURE_CREATE_SRGB ) != 0, entry->samplerFlags ) )
            return false;
        entry->page.SetCount( pitch * entry->height );
        memset( entry->page.Base(), 0, entry->page.Count() );
    }
    auto *pixels = entry->page.Base() + y * pitch + x * bpp;
    writer.SetPixelMemory( entry->format, pixels, pitch );
    s_lightmapLock = { s_modifyTexture, x, y, width, height, pitch, pixels };
    return true;
}

void UnlockLightmapPage()
{
    const auto lock = s_lightmapLock;
    s_lightmapLock = {};
    auto *entry = UIRecord( lock.handle );
    if ( entry && !entry->texture.UpdateRegion( DX11::Context(), lock.x, lock.y, lock.width,
                                               lock.height, lock.pixels, lock.pitch ) )
        Warning( "DX11: cannot upload lightmap page handle %d\n", lock.handle );
}

void UIWriteTexture( int face, int level, int x, int y, int width, int height, ImageFormat format,
                     int stride, const void *pixels )
{
    auto *entry = UIRecord( s_modifyTexture );
    if ( !entry || !pixels || ( entry->flags & ( TEXTURE_CREATE_DEPTHBUFFER |
                                                 TEXTURE_CREATE_RENDERTARGET ) ) )
        return;
    const bool cube = ( entry->flags & TEXTURE_CREATE_CUBEMAP ) != 0;
    if ( unsigned( face ) >= ( cube ? 6u : 1u ) )
        return;
    auto &texture = entry->texture;
    if ( !texture.Levels() )
        texture.CreateMutable( DX11::Device(), entry->width, entry->height, entry->levels,
                               format, format != IMAGE_FORMAT_BC7 || ( entry->flags & TEXTURE_CREATE_SRGB ),
                               entry->samplerFlags, cube );
    if ( !texture.UpdateMip( DX11::Context(), level, x, y, width, height, format,
                             static_cast<const unsigned char *>( pixels ), stride, face ) && !entry->warned )
    {
        entry->warned = true;
        Warning( "DX11: cannot upload texture %d, %dx%d mip %d format %d\n",
                 s_modifyTexture, width, height, level, format );
    }
}

// The legacy texture API transports 3D LUTs through successive TexImage2D calls.
bool UIWriteVolume( int level, int face, int x, int y, int z, int width, int height,
                    ImageFormat format, int pitch, const void *pixels )
{
    auto *entry = UIRecord( s_modifyTexture );
    if ( !entry || entry->depth <= 1 )
        return false;
    if ( level || face || x || y || entry->depth != 32 || width != 32 || height != 32 ||
         ( format != IMAGE_FORMAT_BGRX8888 && format != IMAGE_FORMAT_BGRA8888 && format != IMAGE_FORMAT_RGBA8888 ) ||
         !entry->correction.Upload( z, pixels, pitch, format != IMAGE_FORMAT_RGBA8888 ) )
    {
        if ( !entry->warned )
            Warning( "DX11: unsupported volume %dx%dx%d, format=%d\n", width, height, entry->depth, format );
        entry->warned = true;
    }
    return true;
}
