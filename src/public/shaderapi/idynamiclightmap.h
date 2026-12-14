#pragma once

// Optional synchronous render-thread bridge. The engine uses page IDs and
// MaterialSystem translates them to ShaderAPI handles. Neither retains data.
#define DYNAMIC_LIGHTMAP_PAGE_VERSION "DynamicLightmapPage001"
#define DYNAMIC_LIGHTMAP_TEXTURE_VERSION "DynamicLightmapTexture001"
class IDynamicLightmap
{
public:
    // Null pixels erase this rectangle. RGB is linear UNORM16 with scale 16.
    virtual void Update( int page, int x, int y, int width, int height, const unsigned short *pixels ) = 0;
};

namespace DynamicLightmap
{
inline unsigned short Channel( float total, float baked )
{
    const float delta = total - baked;
    if ( !( delta > 0 ) ) return 0;
    return delta >= 16 ? 65535 : static_cast<unsigned short>( delta * (65535.f / 16.f) + 0.5f );
}

inline bool Fits( int pageWidth, int pageHeight, int x, int y, int width, int height )
{
    return pageWidth > 0 && pageHeight > 0 && width > 0 && height > 0 &&
           x >= 0 && y >= 0 && x <= pageWidth - width && y <= pageHeight - height;
}
}
