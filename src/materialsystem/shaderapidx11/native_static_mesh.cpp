#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_static_mesh.h"
#include "native_device_base.h"
#include "../shaderapidx9/meshbase.h"
#include "shaderapi/ishaderutil.h"
#include <algorithm>
#include <atomic>
#include <climits>
#include <cstring>
#include <numeric>

extern IShaderUtil *g_pShaderUtil;

namespace DX11
{
bool ValidLayout( VertexFormat_t format )
{
    if ( UserDataSize( format ) > 4 || NumBoneWeights( format ) != ( ( format & VERTEX_BONE_INDEX ) ? 2 : 0 ) )
        return false;
    for ( int i = 0; i < VERTEX_MAX_TEXTURE_COORDINATES; ++i )
        if ( TexCoordSize( i, format ) > 4 ) return false;
    return true;
}

int Stride( VertexFormat_t format )
{
    if ( !format || !ValidLayout( format ) ) return 0;
    alignas(32) unsigned char scratch[512];
    VertexDesc_t desc{};
    ComputeVertexDesc( scratch, format, desc );
    return desc.m_ActualVertexSize;
}

MeshStream VertexStorage::Stream( unsigned offset )
{
    if ( !separate ) return { std::as_bytes( std::span( bytes ) ), unsigned( stride ), format, offset, revision };

    // The only custom stream in 491f7e1 meshdx8.cpp:2850,3501 is a
    // non-writable, zero-stride TEXCOORD1. Preserve the packed lock layout
    // and insert that constant coordinate only for the actual upload.
    const int full = Stride( format );
    if ( !stride || !full || offset % stride ) return {};
    if ( revision && expandedRevision == revision )
        return { std::as_bytes( std::span( expanded ) ), unsigned( full ), format, offset / stride * full, revision };
    alignas(32) unsigned char scratch[512];
    VertexDesc_t desc{};
    ComputeVertexDesc( scratch, format, desc );
    const auto prefix = reinterpret_cast<unsigned char *>( desc.m_pTexCoord[1] ) - scratch;
    if ( prefix < 0 || prefix > stride || prefix + 8 > full ) return {};
    const size_t count = bytes.size() / stride;
    const size_t suffix = size_t( (std::min)( stride, full - 8 ) ) - prefix;
    expanded.resize( count * full );
    for ( size_t i = 0; i < count; ++i )
    {
        auto *dst = expanded.data() + i * full;
        const auto *src = bytes.data() + i * stride;
        std::memcpy( dst, src, prefix );
        std::memset( dst + prefix, 0, 8 );
        std::memcpy( dst + prefix + 8, src + prefix, suffix );
    }
    expandedRevision = revision;
    return { std::as_bytes( std::span( expanded ) ), unsigned( full ), format, offset / stride * full, revision };
}

void IndexStorage::Resize( int count )
{
    if ( Size() == 4 ) large.resize( count );
    else small.resize( count );
}

void IndexStorage::Describe( int first, IndexDesc_t &desc )
{
    desc.m_nIndexSize = Size() / 2;
    desc.m_nFirstIndex = first;
    desc.m_nOffset = 0;
    desc.m_pIndices = Size() == 4 ? reinterpret_cast<uint16_t *>( large.data() + first ) : small.data() + first;
}

void IndexStorage::Bind( MeshUpload &upload, int byteOffset ) const
{
    if ( byteOffset < 0 || byteOffset % Size() || byteOffset / Size() > Count() )
    {
        Error( "DX11: invalid index buffer byte offset %d.\n", byteOffset );
        return;
    }
    upload.indexRevision = revision;
    if ( Size() == 4 ) upload.indices32 = std::span( large ).subspan( byteOffset / 4 );
    else upload.indices = std::span( small ).subspan( byteOffset / 2 );
}

SourceMesh::SourceMesh( bool dynamic, Role role, int bytes ) :
    m_vb( std::make_shared<VertexStorage>() ), m_ib( std::make_shared<IndexStorage>() ),
    m_cursor( bytes ), m_role( role ), m_dynamic( dynamic ) {}

uint64_t SourceMesh::NewRevision() const
{
    // A buffer address can be reused immediately after map teardown. A fresh
    // serial on every write prevents stale GPU data from matching a new mesh.
    static std::atomic<uint64_t> next{ 1 };
    return m_dynamic ? 0 : next.fetch_add( 1, std::memory_order_relaxed );
}

void SourceMesh::CheckIdle() const
{
    if ( m_locked || m_cursor.Locked() || m_drawing ) Error( "DX11: cannot replace an active mesh.\n" );
}

void SourceMesh::Configure( VertexFormat_t format, SourceMesh *vb, SourceMesh *ib, VertexFormat_t separate )
{
    CheckIdle();
    auto vertex = vb ? vb->m_vb : nullptr;
    auto index = ib ? ib->m_ib : nullptr;
    if ( vb || ib || m_overrideVB || m_overrideIB || m_vb->format != format )
    {
        m_vb = vertex ? vertex : std::make_shared<VertexStorage>();
        m_ib = index ? index : std::make_shared<IndexStorage>();
        m_overrideVB = vb != nullptr;
        m_overrideIB = ib != nullptr;
        m_drawn = false;
    }
    if ( !vertex )
    {
        m_vb->format = format;
        m_vb->separate = separate;
        m_vb->stride = Stride( format & ~separate );
    }
}

void SourceMesh::Release()
{
    CheckIdle();
    m_vb = std::make_shared<VertexStorage>();
    m_ib = std::make_shared<IndexStorage>();
    m_color.reset();
    m_colorBuffer = nullptr;
    m_flex.reset();
    m_type = MATERIAL_TRIANGLES;
    m_overrideVB = m_overrideIB = m_drawn = false;
}

void SourceMesh::Discard()
{
    CheckIdle();
    if ( m_role != Role::Mesh ) m_cursor.Flush();
    else m_drawn = true;
}

void SourceMesh::Limits( bool untilFlush, int &vertices, int &indices ) const
{
    vertices = VertexCapacity( NativeDeviceBase::Instance()->GetCurrentDynamicVBSize(), m_vb->stride );
    indices = vertices ? ( m_overrideIB ? IndexCount() : INDEX_BUFFER_SIZE ) : 0;
    if ( untilFlush )
    {
        vertices = UntilFlush( vertices, VertexCount() );
        indices = UntilFlush( indices, IndexCount() );
    }
}

int SourceMesh::VertexCount() const
{
    if ( m_role == Role::Vertex ) return m_castEnded ? 0 : m_cursor.Capacity( m_vb->stride );
    return m_vb->stride ? int( m_vb->bytes.size() / m_vb->stride ) : 0;
}

int SourceMesh::IndexCount() const
{
    return m_role == Role::Index ? m_cursor.Capacity( m_ib->Size() ) : m_ib->Count();
}

VertexFormat_t SourceMesh::GetVertexFormat() const
{
    return m_castEnded ? VERTEX_FORMAT_UNKNOWN : m_vb->format;
}

unsigned SourceMesh::ComputeMemoryUsed()
{
    return unsigned( m_vb->bytes.capacity() + m_vb->expanded.capacity() +
                     m_ib->small.capacity() * 2 + m_ib->large.capacity() * 4 );
}

void SourceMesh::SetPrimitiveType( MaterialPrimitiveType_t type )
{
    if ( g_pShaderUtil->OnSetPrimitiveType( this, type ) ) m_type = type;
}

void SourceMesh::SetColorMesh( IMesh *mesh, int offset )
{
    if ( !g_pShaderUtil->OnSetColorMesh( this, mesh, offset ) ) return;
    if ( offset < 0 ) Error( "DX11: negative color stream offset.\n" );
    m_color = mesh ? static_cast<SourceMesh *>( mesh )->m_vb : nullptr;
    m_colorBuffer = mesh;
    m_colorOffset = offset;
}

void SourceMesh::SetFlexMesh( IMesh *mesh, int offset )
{
    if ( !g_pShaderUtil->OnSetFlexMesh( this, mesh, offset ) ) return;
    if ( offset < 0 ) Error( "DX11: negative flex stream offset.\n" );
    if ( mesh ) mesh->MarkAsDrawn();
    m_flex = mesh ? static_cast<SourceMesh *>( mesh )->m_vb : nullptr;
    m_flexOffset = offset;
}

void SourceMesh::Describe( int first, int vertices, int start, int indices, MeshDesc_t &desc )
{
    desc = {};
    if ( vertices && !m_suppressed )
    {
        ComputeVertexDesc( m_vb->bytes.data() + size_t( first ) * m_vb->stride, m_vb->format & ~m_vb->separate, desc );
        desc.m_nFirstVertex = first;
    }
    else ComputeVertexDesc( nullptr, 0, desc );
    if ( indices && !m_suppressed ) m_ib->Describe( start, desc );
    else desc.m_pIndices = m_scratch;
}

void SourceMesh::LockMesh( int vertices, int indices, MeshDesc_t &desc )
{
    CheckIdle();
    g_pShaderUtil->SyncMatrices();
    const bool reset = !m_dynamic || m_drawn;
    m_drawn = false;
    if ( m_overrideVB ) vertices = 0;
    if ( m_overrideIB || m_type == MATERIAL_POINTS ) indices = 0;
    m_firstVertex = reset || m_overrideVB ? 0 : VertexCount();
    m_firstIndex = reset || m_overrideIB ? 0 : IndexCount();
    const int maxVertices = m_dynamic ? VertexCapacity( NativeDeviceBase::Instance()->GetCurrentDynamicVBSize(),
                                                        m_vb->stride ) : INT_MAX / (std::max)( 1, m_vb->stride );
    if ( ( vertices && !m_vb->stride ) || !ValidMeshRange( m_firstVertex, vertices, maxVertices ) ||
         !ValidMeshRange( m_firstIndex, indices, m_dynamic ? INDEX_BUFFER_SIZE : INT_MAX / 2 ) )
    {
        Error( "DX11: mesh lock out of range (%d vertices, %d indices).\n", vertices, indices );
        return;
    }
    m_suppressed = NativeDeviceBase::Instance()->IsDeactivated();
    if ( !m_overrideVB )
    {
        if ( reset && m_dynamic && m_vb.use_count() > 1 )
        {
            auto next = std::make_shared<VertexStorage>();
            next->format = m_vb->format;
            next->stride = m_vb->stride;
            m_vb = std::move( next );
        }
        m_vb->bytes.resize( size_t( m_firstVertex + vertices ) * m_vb->stride );
    }
    if ( !m_overrideIB ) m_ib->Resize( m_firstIndex + indices );
    Describe( m_firstVertex, vertices, m_firstIndex, indices, desc );
    m_locked = true;
}

void SourceMesh::UnlockMesh( int vertices, int indices, MeshDesc_t & )
{
    if ( m_overrideVB || m_suppressed ) vertices = 0;
    if ( m_overrideIB || m_suppressed || m_type == MATERIAL_POINTS ) indices = 0;
    if ( !m_locked || ( !m_overrideVB && !ValidMeshRange( m_firstVertex, vertices, VertexCount() ) ) ||
         ( !m_overrideIB && !ValidMeshRange( m_firstIndex, indices, IndexCount() ) ) )
    {
        Error( "DX11: mesh unlock exceeds reservation.\n" );
        return;
    }
    if ( !m_overrideVB ) m_vb->bytes.resize( size_t( m_firstVertex + vertices ) * m_vb->stride );
    if ( !m_overrideIB ) m_ib->Resize( m_firstIndex + indices );
    if ( !m_overrideVB ) m_vb->revision = NewRevision();
    if ( !m_overrideIB ) m_ib->revision = NewRevision();
    m_locked = false;
}

void SourceMesh::ModifyBegin( int first, int vertices, int start, int indices, MeshDesc_t &desc )
{
    ModifyBeginEx( false, first, vertices, start, indices, desc );
}

void SourceMesh::ModifyBeginEx( bool, int first, int vertices, int start, int indices, MeshDesc_t &desc )
{
    CheckIdle();
    if ( !ValidMeshRange( first, vertices, VertexCount() ) || !ValidMeshRange( start, indices, IndexCount() ) )
    {
        Error( "DX11: mesh edit outside initialized range.\n" );
        return;
    }
    m_suppressed = NativeDeviceBase::Instance()->IsDeactivated();
    Describe( first, vertices, start, indices, desc );
    m_locked = true;
}

void SourceMesh::ModifyEnd( MeshDesc_t & )
{
    if ( !m_locked ) Error( "DX11: mesh edit was not active.\n" );
    m_vb->revision = NewRevision();
    m_ib->revision = NewRevision();
    m_locked = false;
}

void SourceMesh::CopyToMeshBuilder( int first, int vertices, int start, int indices, int offset, CMeshBuilder &builder )
{
    if ( !ValidMeshRange( first, vertices, VertexCount() ) || !ValidMeshRange( start, indices, IndexCount() ) ||
         ( vertices && ( !( m_vb->format & VERTEX_POSITION ) || builder.VertexSize() != m_vb->stride ) ) )
    {
        Error( "DX11: invalid mesh copy range or layout.\n" );
        return;
    }
    if ( vertices )
    {
        std::memcpy( (void *)builder.Position(), m_vb->bytes.data() + size_t( first ) * m_vb->stride,
                     size_t( vertices ) * m_vb->stride );
        builder.AdvanceVertices( vertices );
    }
    for ( int i = 0; i < indices; ++i )
    {
        builder.Index( m_ib->small[start + i] + offset );
        builder.AdvanceIndex();
    }
}

void SourceMesh::Draw( int first, int count )
{
    if ( !g_pShaderUtil->OnDrawMesh( this, first, count ) ) return MarkAsDrawn();
    const CPrimList range( count ? first : -1, count );
    DrawRanges( &range, 1, nullptr );
}

void SourceMesh::DrawModulated( const Vector4D &modulation, int first, int count )
{
    const bool draw = m_dynamic ? g_pShaderUtil->OnDrawMesh( this, first, count ) :
        g_pShaderUtil->OnDrawMeshModulated( this, modulation, first, count );
    if ( !draw ) return MarkAsDrawn();
    const CPrimList range( count ? first : -1, count );
    DrawRanges( &range, 1, &modulation );
}

void SourceMesh::Draw( CPrimList *lists, int count )
{
    if ( !g_pShaderUtil->OnDrawMesh( this, lists, count ) ) return MarkAsDrawn();
    DrawRanges( lists, count, nullptr );
}

void SourceMesh::DrawRanges( const CPrimList *lists, int count, const Vector4D *modulation )
{
    CheckIdle();
    MarkAsDrawn();
    if ( count <= 0 || !VertexCount() ) return;
    auto stream = m_vb->Stream();
    MeshUpload upload{ stream.vertices, {}, stream.stride };
    upload.vertexRevision = stream.revision;
    MeshInstanceData_t instance{};
    if ( const auto color = m_color.lock() )
    {
        upload.color = color->Stream( m_colorOffset );
        instance.m_pColorBuffer = m_colorBuffer;
        instance.m_nColorVertexOffsetInBytes = m_colorOffset;
    }
    if ( m_flex ) upload.flex = m_flex->Stream( m_flexOffset );
    std::vector<uint32_t> points;
    if ( m_type == MATERIAL_POINTS )
    {
        points.resize( VertexCount() );
        std::iota( points.begin(), points.end(), 0u );
        upload.indices32 = points;
    }
    else m_ib->Bind( upload );
    std::vector<MeshSubmission> batch;
    batch.reserve( count );
    for ( int i = 0; i < count; ++i )
    {
        int first = lists[i].m_FirstIndex, n = lists[i].m_NumIndices;
        if ( first == -1 )
        {
            first = 0;
            n = m_type == MATERIAL_POINTS ? VertexCount() : IndexCount();
        }
        if ( !n ) continue;
        batch.push_back( { { uint32_t( m_type ), 0, first, VertexCount(), n, 1 }, upload, stream.format, &instance } );
    }
    if ( batch.empty() ) return;
    m_drawing = true;
    NativeDeviceBase::Instance()->DrawPrimitiveLists( batch.data(), int( batch.size() ), modulation );
    m_drawing = false;
}

IMesh *NativeDeviceFacade::CreateStaticMesh( VertexFormat_t format, const char *, IMaterial *, VertexStreamSpec_t *spec )
{
    VertexFormat_t separate = 0;
    for ( ; spec && spec->iVertexDataElement != VERTEX_FORMAT_UNKNOWN; ++spec )
    {
        if ( spec->iStreamSpec == VertexStreamSpec_t::STREAM_DEFAULT ) continue;
        if ( spec->iVertexDataElement != VERTEX_TEXCOORD_SIZE( 1, 2 ) )
        {
            Error( "DX11: unsupported static mesh custom stream.\n" );
            return nullptr;
        }
        separate |= spec->iVertexDataElement;
    }
    if ( !ValidLayout( format ) || ( separate && TexCoordSize( 1, format ) != 2 ) )
    {
        Error( "DX11: invalid static mesh format.\n" );
        return nullptr;
    }
    auto *mesh = new SourceMesh( false );
    mesh->Configure( format, nullptr, nullptr, separate );
    return mesh;
}

void NativeDeviceFacade::DestroyStaticMesh( IMesh *mesh )
{
    if ( !mesh ) return;
    if ( mesh->IsDynamic() ) Error( "DX11: cannot destroy a dynamic mesh as a static mesh.\n" );
    else
    {
        auto *source = static_cast<SourceMesh *>( mesh );
        UnbindStreams( source );
        delete source;
    }
}
}
