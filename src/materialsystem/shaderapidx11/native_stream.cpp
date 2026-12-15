#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <climits>
#include "native_static_mesh.h"
#include "native_device_base.h"
#include "../shaderapidx9/hardwareconfig.h"
#include "../shaderapidx9/meshbase.h"
#include "shaderapi/ishaderutil.h"

extern IShaderUtil *g_pShaderUtil;

namespace DX11
{
namespace
{
struct VertexBinding
{
    SourceMesh *buffer = nullptr;
    VertexFormat_t format = 0;
    int offset = 0, first = 0, count = 0, stride = 0;
};
struct Bindings
{
    VertexBinding vertex[3];
    SourceMesh *index = nullptr;
    int indexOffset = 0;

    void Unbind( SourceMesh *buffer )
    {
        for ( auto &slot : vertex ) if ( slot.buffer == buffer ) slot = {};
        if ( index == buffer ) { index = nullptr; indexOffset = 0; }
    }
};
Bindings bound;
std::unique_ptr<SourceMesh> dynamicVertices[3], dynamicIndices;
}

void UnbindStreams( SourceMesh *buffer ) { bound.Unbind( buffer ); }

void ReleaseStreams( bool discardOnly )
{
    bound = {};
    const auto clear = [discardOnly]( std::unique_ptr<SourceMesh> &buffer )
    {
        if ( !discardOnly ) buffer.reset();
        else if ( buffer ) buffer->Discard();
    };
    for ( auto &buffer : dynamicVertices ) clear( buffer );
    clear( dynamicIndices );
}

void SourceMesh::BeginCastBuffer( VertexFormat_t format )
{
    CheckIdle();
    if ( !m_dynamic || !Stride( format ) || ( GetVertexFormat() && GetVertexFormat() != format ) )
    {
        Error( "DX11: invalid vertex buffer cast.\n" );
        return;
    }
    m_vb->format = format;
    m_vb->stride = Stride( format );
    m_castEnded = false;
    if ( !g_pHardwareConfig->SupportsStreamOffset() ) m_cursor.Align( m_vb->stride );
}

void SourceMesh::BeginCastBuffer( MaterialIndexFormat_t format )
{
    if ( !m_dynamic || format != IndexFormat() ) Error( "DX11: invalid index buffer cast.\n" );
}

void SourceMesh::EndCastBuffer()
{
    CheckIdle();
    if ( m_role == Role::Vertex ) m_castEnded = true;
}

int SourceMesh::GetRoomRemaining() const
{
    return m_castEnded ? 0 : m_cursor.Remaining( RecordSize() );
}

bool SourceMesh::Lock( int count, bool append, VertexDesc_t &desc )
{
    g_pShaderUtil->SyncMatrices();
    desc = {};
    const int stride = m_vb->stride;
    if ( m_role == Role::Mesh && !m_locked && !m_cursor.Locked() && count > 0 && stride && count <= INT_MAX / stride )
        m_cursor = StreamCursor( count * stride );
    if ( m_locked || m_castEnded || NativeDeviceBase::Instance()->IsDeactivated() ||
         !m_cursor.Begin( count, stride, m_dynamic, append ) )
    {
        ComputeVertexDesc( nullptr, 0, desc );
        return false;
    }
    const int start = m_cursor.End();
    m_vb->bytes.resize( start + count * stride );
    ComputeVertexDesc( m_vb->bytes.data() + start, m_vb->format & ~m_vb->separate, desc );
    if ( g_pHardwareConfig->SupportsStreamOffset() ) desc.m_nOffset = start;
    else desc.m_nFirstVertex = start / stride;
    return true;
}

bool SourceMesh::Lock( int count, bool append, IndexDesc_t &desc )
{
    g_pShaderUtil->SyncMatrices();
    desc = {};
    const int stride = m_ib->Size();
    if ( m_role == Role::Mesh && !m_locked && !m_cursor.Locked() && count > 0 && count <= INT_MAX / stride )
        m_cursor = StreamCursor( count * stride );
    if ( m_locked || NativeDeviceBase::Instance()->IsDeactivated() ||
         !m_cursor.Begin( count, stride, m_dynamic, append ) )
    {
        desc.m_pIndices = m_scratch;
        return false;
    }
    const int first = m_cursor.End() / stride;
    m_ib->Resize( first + count );
    m_ib->Describe( first, desc );
    if ( g_pHardwareConfig->SupportsStreamOffset() )
    {
        desc.m_nFirstIndex = 0;
        desc.m_nOffset = m_cursor.End();
    }
    return true;
}

void SourceMesh::Unlock( int count, VertexDesc_t & )
{
    if ( !m_cursor.Locked() ) return;
    if ( !m_cursor.Finish( count ) ) Error( "DX11: vertex unlock exceeds reservation.\n" );
    m_vb->bytes.resize( m_cursor.End() );
    m_vb->revision = NewRevision();
}

void SourceMesh::Unlock( int count, IndexDesc_t & )
{
    if ( !m_cursor.Locked() ) return;
    if ( !m_cursor.Finish( count ) ) Error( "DX11: index unlock exceeds reservation.\n" );
    m_ib->Resize( m_cursor.End() / m_ib->Size() );
    m_ib->revision = NewRevision();
}

void SourceMesh::ModifyBegin( bool, int first, int count, IndexDesc_t &desc )
{
    CheckIdle();
    if ( !ValidMeshRange( first, count, m_ib->Count() ) )
    {
        Error( "DX11: index edit outside initialized range.\n" );
        return;
    }
    desc = {};
    if ( count ) m_ib->Describe( first, desc );
    else desc.m_pIndices = m_scratch;
    m_locked = true;
}

void SourceMesh::ModifyEnd( IndexDesc_t & )
{
    m_ib->revision = NewRevision();
    if ( !m_locked ) Error( "DX11: index edit was not active.\n" );
    m_locked = false;
}

void SourceMesh::ValidateData( int count, const VertexDesc_t &desc )
{
    if ( count < 0 || ( count && !m_suppressed && !m_overrideVB &&
         ( !desc.m_pPosition || desc.m_ActualVertexSize != m_vb->stride ) ) )
        Error( "DX11: invalid vertex descriptor.\n" );
}

void SourceMesh::ValidateData( int count, const IndexDesc_t &desc )
{
    if ( count < 0 || ( count && m_type != MATERIAL_POINTS && !m_suppressed && !m_overrideIB &&
         ( !desc.m_pIndices || desc.m_nIndexSize != unsigned( m_ib->Size() / 2 ) ) ) )
        Error( "DX11: invalid index descriptor.\n" );
}

void SourceMesh::ValidateData( int vertices, int indices, const MeshDesc_t &desc )
{
    ValidateData( vertices, static_cast<const VertexDesc_t &>( desc ) );
    ValidateData( indices, static_cast<const IndexDesc_t &>( desc ) );
}

void SourceMesh::Spew( int count, const VertexDesc_t &desc )
{
    ValidateData( count, desc );
    Msg( "DX11: %d vertices, stride %d.\n", count, desc.m_ActualVertexSize );
    if ( desc.m_VertexSize_Position )
        for ( int i = 0; i < count; ++i )
        {
            const float *p = OffsetFloatPointer( desc.m_pPosition, i, desc.m_VertexSize_Position );
            Msg( "%d: %g %g %g\n", i, p[0], p[1], p[2] );
        }
}

void SourceMesh::Spew( int count, const IndexDesc_t &desc )
{
    ValidateData( count, desc );
    if ( !desc.m_nIndexSize ) return;
    for ( int i = 0; i < count; ++i )
        Msg( "%d: %u\n", i, desc.m_nIndexSize == 1 ? unsigned( desc.m_pIndices[i] ) :
            reinterpret_cast<const uint32_t *>( desc.m_pIndices )[i] );
}

void SourceMesh::Spew( int vertices, int indices, const MeshDesc_t &desc )
{
    Spew( vertices, static_cast<const VertexDesc_t &>( desc ) );
    Spew( indices, static_cast<const IndexDesc_t &>( desc ) );
}

IVertexBuffer *NativeDeviceFacade::CreateVertexBuffer( ShaderBufferType_t type, VertexFormat_t format,
                                                       int count, const char * )
{
    const int stride = format ? Stride( format ) : 1;
    if ( type < 0 || type >= SHADER_BUFFER_TYPE_COUNT || !stride || count <= 0 || count > INT_MAX / stride )
    {
        Warning( "DX11: invalid vertex buffer type, format or size.\n" );
        return nullptr;
    }
    auto *buffer = new SourceMesh( IsDynamicBufferType( type ), SourceMesh::Role::Vertex, count * stride );
    buffer->Configure( format, nullptr, nullptr );
    return buffer;
}

IIndexBuffer *NativeDeviceFacade::CreateIndexBuffer( ShaderBufferType_t type, MaterialIndexFormat_t format,
                                                     int count, const char * )
{
    if ( format == MATERIAL_INDEX_FORMAT_UNKNOWN )
    {
        format = MATERIAL_INDEX_FORMAT_16BIT;
        count /= 2;
    }
    const int stride = format == MATERIAL_INDEX_FORMAT_16BIT ? 2 : 4;
    if ( ( type != SHADER_BUFFER_TYPE_STATIC && type != SHADER_BUFFER_TYPE_DYNAMIC ) ||
         ( format != MATERIAL_INDEX_FORMAT_16BIT && format != MATERIAL_INDEX_FORMAT_32BIT ) ||
         count <= 0 || count > INT_MAX / stride )
    {
        Warning( "DX11: invalid index buffer type, format or size.\n" );
        return nullptr;
    }
    auto *buffer = new SourceMesh( IsDynamicBufferType( type ), SourceMesh::Role::Index, count * stride );
    buffer->SetIndexFormat( format );
    return buffer;
}

void NativeDeviceFacade::DestroyVertexBuffer( IVertexBuffer *buffer )
{
    if ( !buffer ) return;
    auto *source = static_cast<SourceMesh *>( buffer );
    for ( auto &item : dynamicVertices )
        if ( source == item.get() ) { Error( "DX11: cannot destroy shared dynamic VB.\n" ); return; }
    bound.Unbind( source );
    delete source;
}

void NativeDeviceFacade::DestroyIndexBuffer( IIndexBuffer *buffer )
{
    if ( !buffer ) return;
    auto *source = static_cast<SourceMesh *>( buffer );
    if ( source == dynamicIndices.get() ) { Error( "DX11: cannot destroy shared dynamic IB.\n" ); return; }
    bound.Unbind( source );
    delete source;
}

IVertexBuffer *NativeDeviceFacade::GetDynamicVertexBuffer( int stream, VertexFormat_t format, bool )
{
    if ( unsigned( stream ) >= std::size( dynamicVertices ) || CompressionType( format ) != VERTEX_COMPRESSION_NONE ||
         Owner().IsInSelectionMode() )
    {
        Warning( "DX11: unsupported dynamic vertex stream %d, compression or selection.\n", stream );
        return nullptr;
    }
    auto &buffer = dynamicVertices[stream];
    if ( !buffer ) buffer = std::make_unique<SourceMesh>( true, SourceMesh::Role::Vertex, DYNAMIC_VERTEX_BUFFER_MEMORY );
    return buffer.get();
}

IIndexBuffer *NativeDeviceFacade::GetDynamicIndexBuffer()
{
    if ( Owner().IsInSelectionMode() )
    {
        Warning( "DX11: selection index buffers are unavailable.\n" );
        return nullptr;
    }
    if ( !dynamicIndices ) dynamicIndices = std::make_unique<SourceMesh>( true, SourceMesh::Role::Index, INDEX_BUFFER_SIZE * 2 );
    return dynamicIndices.get();
}

void NativeDeviceBase::BindVertexBuffer( int stream, IVertexBuffer *buffer, int offset, int first, int count,
                                          VertexFormat_t format, int repetitions )
{
    if ( unsigned( stream ) >= std::size( bound.vertex ) )
    {
        Error( "DX11: unsupported vertex stream %d.\n", stream );
        return;
    }
    auto &slot = bound.vertex[stream];
    slot = {};
    if ( !buffer ) return;
    auto *source = static_cast<SourceMesh *>( buffer );
    const int stride = source->Vertices().stride;
    if ( !stride || offset < 0 || first < 0 || count < 0 || repetitions != 1 ||
         uint64_t( offset ) + ( uint64_t( first ) + count ) * stride > source->Vertices().bytes.size() )
    {
        Error( "DX11: invalid bound vertex range or repetition count.\n" );
        return;
    }
    slot = { source, format ? format : source->Vertices().format, offset, first, count, stride };
}

void NativeDeviceBase::BindIndexBuffer( IIndexBuffer *buffer, int offset )
{
    bound.index = static_cast<SourceMesh *>( buffer );
    bound.indexOffset = buffer ? offset : 0;
}

void NativeDeviceBase::Draw( MaterialPrimitiveType_t primitive, int first, int count )
{
    if ( !count || IsDeactivated() ) return;
    const auto &vb = bound.vertex[0];
    if ( !vb.buffer || !bound.index )
    {
        Warning( "DX11: Draw requires both a vertex and an index buffer.\n" );
        return;
    }
    MeshUpload upload{};
    for ( unsigned i = 0; i < std::size( bound.vertex ); ++i )
    {
        const auto &slot = bound.vertex[i];
        if ( !slot.buffer ) continue;
        const auto bytes = std::as_bytes( std::span( slot.buffer->Vertices().bytes ) );
        const size_t size = ( size_t( slot.first ) + slot.count ) * slot.stride;
        if ( slot.offset + size > bytes.size() )
        {
            Warning( "DX11: bound vertex data was discarded before drawing.\n" );
            return;
        }
        if ( !i )
        {
            upload.vertices = bytes.subspan( slot.offset, size );
            upload.stride = slot.stride;
            upload.vertexRevision = slot.buffer->Vertices().revision;
            upload.minVertex = slot.first;
        }
        else
        {
            auto &stream = i == 1 ? upload.color : upload.flex;
            stream = { bytes, unsigned( slot.stride ), slot.format, unsigned( slot.offset ), slot.buffer->Vertices().revision };
        }
    }
    bound.index->Indices().Bind( upload, bound.indexOffset );
    DrawDynamicMesh( { uint32_t( primitive ), 0, first, vb.count, count, 1 }, upload, vb.format, nullptr );
}
}
