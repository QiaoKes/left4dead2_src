#pragma once

namespace RenderCapture
{
inline void HexBytes( FILE *file, const void *buffer, size_t size )
{
    constexpr char digits[] = "0123456789abcdef";
    const auto *src = static_cast<const unsigned char *>( buffer );
    char text[8192];
    while ( size )
    {
        size_t n = size > sizeof(text)/2 ? sizeof(text)/2 : size;
        for ( size_t i = 0; i < n; ++i )
        {
            text[2*i] = digits[src[i] >> 4];
            text[2*i+1] = digits[src[i] & 15];
        }
        std::fwrite( text, 2, n, file );
        src += n;
        size -= n;
    }
}

// Never trust a texture handle as an immutable identifier. Font atlases can
// change in place between consecutive draws. Cache only full payload owners.
struct CachedImage
{
    std::vector<unsigned char> rgba;
    unsigned long long frame = 0;
    unsigned draw = 0;
    unsigned width = 0;
};

struct ModelImage : CachedImage
{
    unsigned height = 0, levels = 0;
    int format = -1;
};

// Reuse texture payloads across the alternating models in a crowd. Each
// sampler has its own bounded FIFO so references always stay within a slot.
struct ModelImageCache
{
    std::vector<ModelImage> entries;
    size_t allocated = 0;

    const ModelImage *Find( const ModelImage &image ) const
    {
        for ( const auto &prev : entries )
            if ( prev.width == image.width && prev.height == image.height &&
                 prev.levels == image.levels && prev.format == image.format && prev.rgba == image.rgba )
                return &prev;
        return nullptr;
    }

    void Remember( ModelImage &&image )
    {
        constexpr size_t limit = 16u << 20;
        const size_t size = image.rgba.capacity();
        if ( size > limit ) return;
        while ( entries.size() >= 64 || allocated + size > limit )
        {
            allocated -= entries.front().rgba.capacity();
            entries.erase( entries.begin() );
        }
        entries.push_back( std::move(image) );
        allocated += size;
    }
};

inline const char *ReadModelImage( ModelImage &image, IDirect3DBaseTexture *base, Texture expected )
{
    if ( !base || base->GetType() != D3DRTYPE_TEXTURE ) return "missing model texture";
    auto *texture = static_cast<IDirect3DTexture *>(base);
    image.levels = texture->GetLevelCount();
    if ( !image.levels || image.levels > 12 || expected.width > 2048 || expected.height > 2048 )
        return "model texture outside capture limits";
    image.width = expected.width;
    image.height = expected.height;
    for ( unsigned level = 0; level < image.levels; ++level )
    {
        D3DSURFACE_DESC desc{};
        if ( FAILED(texture->GetLevelDesc( level, &desc )) ||
             desc.Width != (std::max)(1u, image.width >> level) ||
             desc.Height != (std::max)(1u, image.height >> level) )
            return "model mip dimensions";
        const bool compressed = desc.Format == D3DFMT_DXT5;
        if ( !compressed && desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_X8R8G8B8 )
            return "model texture format";
        image.format = compressed ? 15 : desc.Format == D3DFMT_A8R8G8B8 ? 12 : 16;
        const unsigned rows = compressed ? (desc.Height + 3) / 4 : desc.Height;
        const unsigned pitch = compressed ? (desc.Width + 3) / 4 * 16 : desc.Width * 4;
        const size_t start = image.rgba.size();
        image.rgba.resize( start + rows * pitch );
        D3DLOCKED_RECT rect{};
        if ( FAILED(texture->LockRect( level, &rect, nullptr, D3DLOCK_READONLY )) )
            return "model texture read lock failed";
        bool valid = rect.pBits && rect.Pitch >= int(pitch);
        if ( valid )
            for ( unsigned row = 0; row < rows; ++row )
                std::memcpy( image.rgba.data() + start + row * pitch,
                             static_cast<const unsigned char *>(rect.pBits) + size_t(row) * rect.Pitch, pitch );
        if ( FAILED(texture->UnlockRect( level )) || !valid ) return "model texture read failed";
    }
    return nullptr;
}

template<class TextureAt>
const char *WriteModelInputs( Ticket t, const Draw &d, const Geometry *g, TextureAt get,
                              unsigned cull, const BOOL *flags )
{
    if ( !d.ps.name || std::strcmp(d.ps.name, "infected_ps30") || d.ps.fixed != 60 || d.ps.dynamic > 0 ||
         (d.vs.fixed != 16 && d.vs.fixed != 0) || d.vs.dynamic > 0 || !flags )
        return "unsupported infected variant";
    if ( !g || d.base || d.vertices <= 0 || !d.indices || d.first < 0 || d.indices % 3 ||
         g->model.size() != size_t(d.vertices) || unsigned(d.first) < g->firstIndex ||
         size_t(d.first) - g->firstIndex + d.indices > g->indices.size() )
        return "missing model mesh range";
    std::vector<unsigned short> indices( d.indices );
    for ( int i = 0; i < d.indices; ++i )
    {
        int vertex = g->indices[d.first - g->firstIndex + i] - g->firstVertex;
        if ( vertex < 0 || vertex >= d.vertices ) return "model index outside vertex range";
        indices[i] = static_cast<unsigned short>(vertex);
    }
    constexpr unsigned slots[]{ 0, 4, 5, 7 };
    static ModelImageCache cache[4];
    ModelImage images[4];
    const ModelImage *reuse[4]{};
    static size_t budget = 128u << 20;
    size_t payload = g->model.size() * sizeof(ModelVertex) + indices.size() * 2;
    for ( unsigned i = 0; i < 4; ++i )
    {
        unsigned slot = slots[i];
        if ( !(d.samplerMask & (1u << slot)) ) return "model sampler disabled";
        auto &img = images[i];
        if ( const char *error = ReadModelImage( img, get(slot), d.textures[slot] ) ) return error;
        reuse[i] = cache[i].Find( img );
        if ( !reuse[i] ) payload += img.rgba.size();
    }
    if ( payload > budget ) return "model capture budget exhausted";
    budget -= payload;
    auto *file = t.file;
    std::fprintf( file, ",\"inputs\":{\"kind\":\"infected\",\"cull\":%u,\"vbBool\":[%d,%d,%d,%d],\"vb\":\"",
                  cull, !!flags[0], !!flags[1], !!flags[2], !!flags[3] );
    HexBytes( file, g->model.data(), g->model.size() * sizeof(ModelVertex) );
    std::fputs( "\",\"ib\":\"", file );
    HexBytes( file, indices.data(), indices.size() * 2 );
    std::fputs( "\",\"images\":{", file );
    for ( unsigned i = 0; i < 4; ++i )
    {
        auto &img = images[i];
        std::fprintf( file, "%s\"%u\":{\"format\":%d,\"mips\":%u,\"data\":", i ? "," : "",
                      slots[i], img.format, img.levels );
        if ( reuse[i] ) std::fprintf( file, "[%llu,%u]", reuse[i]->frame, reuse[i]->draw );
        else
        {
            std::fputc( '"', file );
            HexBytes( file, img.rgba.data(), img.rgba.size() );
            std::fputc( '"', file );
            img.frame = t.frame;
            img.draw = t.draw;
            cache[i].Remember( std::move(img) );
        }
        std::fputc( '}', file );
    }
    std::fputs( "}}", file );
    return nullptr;
}

inline const char *WriteInputs( Ticket t, const Draw &d, const Geometry *g, IDirect3DBaseTexture *base, unsigned cull )
{
    if ( !d.vs.name || !d.ps.name || std::strcmp( d.vs.name, "vertexlit_and_unlit_generic_vs30" ) ||
         std::strcmp( d.ps.name, "vertexlit_and_unlit_generic_ps30" ) || d.vs.dynamic > 0 || d.ps.dynamic > 0 ||
         !( ( d.vs.fixed == 16 && d.ps.fixed == 256 ) || ( d.vs.fixed == 98320 && d.ps.fixed == 7864576 ) ) )
        return "unsupported shader pair";
    if ( !g || d.base || d.vertices <= 0 || d.indices <= 0 || d.first < 0 || d.indices % 3 ||
         g->vertices.size() != size_t(d.vertices) || unsigned(d.first) < g->firstIndex ||
         size_t(d.first) - g->firstIndex + d.indices > g->indices.size() )
        return "missing dynamic mesh range";

    std::vector<unsigned short> indices( d.indices );
    for ( int i = 0; i < d.indices; ++i )
    {
        int vertex = g->indices[d.first - g->firstIndex + i] - g->firstVertex;
        if ( vertex < 0 || vertex >= d.vertices ) return "index outside vertex range";
        indices[i] = static_cast<unsigned short>( vertex );
    }
    if ( !base || !(d.samplerMask & 1) || base->GetType() != D3DRTYPE_TEXTURE )
        return "missing texture";
    auto *texture = static_cast<IDirect3DTexture *>(base);
    D3DSURFACE_DESC desc{};
    if ( FAILED( texture->GetLevelDesc( 0, &desc ) ) || texture->GetLevelCount() != 1 ||
         desc.Width != unsigned(d.textures[0].width) || desc.Height != unsigned(d.textures[0].height) ||
         !desc.Width || !desc.Height || desc.Width > 1024 || desc.Height > 1024 ||
         (desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_A8B8G8R8) )
        return "unsupported texture layout";

    CachedImage image;
    image.frame = t.frame;
    image.draw = t.draw;
    image.width = desc.Width;
    image.rgba.resize( desc.Width * desc.Height * 4 );
    D3DLOCKED_RECT locked{};
    if ( FAILED( texture->LockRect( 0, &locked, nullptr, D3DLOCK_READONLY ) ) )
        return "texture read lock failed";
    if ( !locked.pBits || locked.Pitch < int(desc.Width * 4) )
    {
        texture->UnlockRect( 0 );
        return "invalid texture pitch";
    }
    for ( unsigned y = 0; y < desc.Height; ++y )
    {
        const auto *row = static_cast<const unsigned char *>(locked.pBits) + size_t(y) * locked.Pitch;
        auto *dst = image.rgba.data() + size_t(y) * desc.Width * 4;
        std::memcpy( dst, row, desc.Width * 4 );
        if ( desc.Format == D3DFMT_A8R8G8B8 )
            for ( unsigned x = 0; x < desc.Width; ++x ) std::swap( dst[4*x], dst[4*x+2] );
    }
    if ( FAILED( texture->UnlockRect( 0 ) ) ) return "texture unlock failed";

    static CachedImage cache[8];
    static unsigned next = 0;
    const CachedImage *ref = nullptr;
    for ( const auto &entry : cache )
        if ( entry.width == desc.Width && image.rgba == entry.rgba ) { ref = &entry; break; }

    // Bound payload growth independently of the state trace draw limit.
    static size_t budget = 256u << 20;
    const size_t bytes = g->vertices.size() * sizeof(InputVertex) + indices.size() * sizeof(unsigned short)
                         + ( ref ? 0 : image.rgba.size() );
    if ( bytes > budget ) return "capture input budget exhausted";
    budget -= bytes;
    FILE *file = t.file;
    std::fprintf( file, ",\"inputs\":{\"mips\":1,\"cull\":%u,\"vb\":\"", cull );
    HexBytes( file, g->vertices.data(), g->vertices.size() * sizeof(InputVertex) );
    std::fputs( "\",\"ib\":\"", file );
    HexBytes( file, indices.data(), indices.size() * sizeof(unsigned short) );
    std::fputs( "\",\"rgba\":", file );
    if ( ref ) std::fprintf( file, "[%llu,%u]", ref->frame, ref->draw );
    else
    {
        std::fputc( '"', file );
        HexBytes( file, image.rgba.data(), image.rgba.size() );
        std::fputc( '"', file );
        cache[next++ % 8] = std::move(image);
    }
    std::fputc( '}', file );
    return nullptr;
}
}
