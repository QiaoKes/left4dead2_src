#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include <array>
#include <climits>
#include <utility>
#include "native_debug.h"
#include "native_device.h"
#include "native_textures.h"
#include "tier0/platform.h"
#include "materialsystem/idebugtextureinfo.h"
#include "texture_group_names.h"
#include "tier1/KeyValues.h"
#include "tier1/interface.h"

namespace DX11
{
namespace
{
int TextureBytes( const TextureDesc &desc, bool topOnly = false )
{
    if ( desc.format == IMAGE_FORMAT_NV_NULL ) return 0;
    if ( desc.depthStencil )
        return int( desc.width * desc.height * ( desc.format == IMAGE_FORMAT_NV_DST16 ||
                                                  desc.format == IMAGE_FORMAT_ATI_DST16 ? 2 : 4 ) );
    // Match the PC count of logical bytes, independent of driver padding,
    // temporary expanded render targets or the number of rotating copies.
    int64_t size = 0;
    for ( UINT level = 0; level < ( topOnly ? 1u : desc.levels ); ++level )
    {
        size += ImageLoader::GetMemRequired( (std::max)( 1u, desc.width >> level ),
                                            (std::max)( 1u, desc.height >> level ),
                                            (std::max)( 1u, desc.depth >> level ), desc.format, false );
    }
    if ( desc.cube && !topOnly ) size *= 6;
    return int( (std::min)( size, int64_t( INT_MAX ) ) );
}

void Row( KeyValues &list, const char *name, const char *group, const char *format,
          int bytes, int width, int height, int peak, int binds, int count )
{
    auto *key = list.CreateNewKey();
    key->SetString( "Name", name );
    key->SetString( "TexGroup", group );
    key->SetString( "Format", format );
    key->SetInt( "Size", bytes );
    key->SetInt( "Width", width );
    key->SetInt( "Height", height );
    key->SetInt( "BindsMax", peak );
    key->SetInt( "BindsFrame", binds );
    if ( count > 1 ) key->SetInt( "Count", count );
}
}

class NativeDebug final : public IDebugTextureInfo
{
public:
    void EnableDebugTextureList( bool enable ) override { m_enabled = enable; }
    void EnableGetAllTextures( bool enable ) override { m_all = enable; }
    KeyValues *GetDebugTextureList() override { return m_list; }
    int GetTextureMemoryUsed( TextureMemoryType type ) override
    {
        if ( type <= MEMORY_RESERVED_MIN || type >= MEMORY_RESERVED_MAX ) return 0;
        return int( (std::min)( m_memory[type], int64_t( INT_MAX ) ) );
    }
    bool IsDebugTextureListFresh( int frames ) override
    {
        return frames >= 0 && m_export <= m_frame && m_frame - m_export <= uint64_t( frames );
    }
    bool SetDebugTextureRendering( bool enable ) override { return std::exchange( m_drawing, enable ); }

    void Begin( uint64_t frame )
    {
        m_frame = frame;
        m_memory[MEMORY_BOUND_LAST_FRAME] = 0;
    }

    void Bind( unsigned slot, int handle )
    {
        if ( slot >= m_slots.size() || std::exchange( m_slots[slot], handle ) == handle || !handle ) return;
        auto *entry = Textures().Find( handle );
        if ( !entry ) return;
        if ( entry->lastBound != m_frame )
        {
            entry->lastBound = m_frame;
            entry->binds = 0;
            m_memory[MEMORY_BOUND_LAST_FRAME] += TextureBytes( entry->desc );
        }
        if ( !m_drawing ) ++entry->binds;
        entry->peak = (std::max)( entry->peak, entry->binds );
    }

    void Export()
    {
        if ( !m_enabled || !BackBuffer() || !DepthBuffer() ) return;
        m_export = m_frame;
        if ( m_list ) m_list->deleteThis();
        m_list = new KeyValues( "TextureList" );
        for ( int i = MEMORY_TOTAL_LOADED; i < MEMORY_RESERVED_MAX; ++i ) m_memory[i] = 0;
        for ( const auto &[handle, entry] : Textures().m_entries )
        {
            const auto &desc = entry.desc;
            const int bytes = TextureBytes( desc );
            m_memory[MEMORY_TOTAL_LOADED] += bytes;
            auto largest = (std::max)( { desc.width, desc.height, desc.depth } );
            if ( desc.levels > 1 && largest > 4 )
            {
                // shaderapidx8.cpp:4712,4721 both accumulate into picmip 1.
                const int top = TextureBytes( desc, true );
                int reduced = bytes - top;
                m_memory[MEMORY_ESTIMATE_PICMIP_1] += reduced;
                if ( largest > 8 )
                {
                    const int ratio = ( desc.width > 8 ? 2 : 1 ) * ( desc.height > 8 ? 2 : 1 ) * ( desc.depth > 8 ? 2 : 1 );
                    reduced -= top / ratio;
                }
                m_memory[MEMORY_ESTIMATE_PICMIP_1] += reduced;
            }
            else
            {
                m_memory[MEMORY_ESTIMATE_PICMIP_1] += bytes;
                m_memory[MEMORY_ESTIMATE_PICMIP_2] += bytes;
            }
            if ( !m_all && entry.lastBound != m_frame ) continue;
            const auto &id = entry.identity;
            Row( *m_list, id.name.c_str(), id.group.c_str(), ImageLoader::GetName( desc.format ),
                 bytes, desc.width, desc.height, entry.peak, entry.lastBound == m_frame ? entry.binds : 0, id.frames );
        }
        for ( const char *name : { "BACKBUFFER", "FRONTBUFFER", "DEPTHBUFFER" } )
            Row( *m_list, name, TEXTURE_GROUP_RENDER_TARGET, "32 bit buffer", Width() * Height() * 4,
                 Width(), Height(), 1, 1, 1 );
    }

    void Reset()
    {
        if ( m_list ) m_list->deleteThis();
        m_list = nullptr;
        m_frame = m_export = 0;
        m_memory.fill( 0 );
        m_slots.fill( 0 );
        m_drawing = false;
    }

private:
    KeyValues *m_list = nullptr;
    bool m_enabled = false, m_all = false, m_drawing = false;
    uint64_t m_frame = 0, m_export = 0;
    std::array<int64_t, MEMORY_RESERVED_MAX> m_memory{};
    std::array<int, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT> m_slots{};
};

static NativeDebug debugTextures;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( NativeDebug, IDebugTextureInfo, DEBUG_TEXTURE_INFO_VERSION, debugTextures )

void BeginTextureFrame( uint64_t frame ) { debugTextures.Begin( frame ); }
void RecordTextureBinding( unsigned slot, int handle ) { debugTextures.Bind( slot, handle ); }
void EndTextureFrame() { debugTextures.Export(); }
void ResetTextureInfo() { debugTextures.Reset(); }
}
