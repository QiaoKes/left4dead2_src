#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_mesh.h"
#include "native_device.h"
#include "mathlib/mathlib.h"
#include "native_device_base.h"
#include "../shaderapidx9/meshbase.h"
#include "shaderapi/ishaderutil.h"

extern IShaderUtil *g_pShaderUtil;

namespace DX11
{
namespace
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

// Unbuffered PC dynamic mesh. Appends until the first lock after Draw.
// The CPU ranges remain alive through all synchronous material passes.
class DynamicMesh final : public IMesh
{
    std::vector<unsigned char> m_vertices;
    std::vector<uint16_t> m_indices;
    alignas(4) uint16_t m_scratchIndices[12]{};
    VertexFormat_t m_format = 0;
    MaterialPrimitiveType_t m_type = MATERIAL_TRIANGLES;
    int m_stride = 0, m_vertexCount = 0, m_indexCount = 0;
    bool m_drawn = false, m_locked = false, m_drawing = false, m_suppressed = false;

    static NativeDeviceBase &Api() { return *NativeDeviceBase::Instance(); }
    static void Missing( const char *method )
    {
        Error( "DX11: dynamic mesh does not support %s.\n", method );
    }
    void CheckIdle() const
    {
        if ( m_locked || m_drawing ) Error( "DX11: cannot replace an active mesh.\n" );
    }
public:
    void Configure( VertexFormat_t format, int stride )
    {
        CheckIdle();
        if ( format != m_format )
        {
            m_format = format;
            m_stride = stride;
            m_vertexCount = m_indexCount = 0;
        }
    }
    void Release()
    {
        CheckIdle();
        std::vector<unsigned char>().swap( m_vertices );
        std::vector<uint16_t>().swap( m_indices );
        m_vertexCount = m_indexCount = m_stride = 0;
        m_drawn = false;
        m_format = 0;
        m_type = MATERIAL_TRIANGLES;
    }
    int Capacity() const { return VertexCapacity( Api().GetCurrentDynamicVBSize(), m_stride ); }
    void Remaining( int &vertices, int &indices ) const
    {
        vertices = UntilFlush( vertices, m_vertexCount );
        indices = UntilFlush( indices, m_indexCount );
    }
    int VertexCount() const override { return m_vertexCount; }
    int IndexCount() const override { return m_indexCount; }
    VertexFormat_t GetVertexFormat() const override { return m_format; }
    MaterialIndexFormat_t IndexFormat() const override { return MATERIAL_INDEX_FORMAT_16BIT; }
    bool IsDynamic() const override { return true; }
    IMesh *GetMesh() override { return this; }
    void MarkAsDrawn() override { m_drawn = true; }
    void SetPrimitiveType( MaterialPrimitiveType_t type ) override
    {
        if ( type != MATERIAL_TRIANGLES ) Missing( "non-triangle lists" );
        m_type = type;
    }
    unsigned ComputeMemoryUsed() override
    {
        return static_cast<unsigned>( m_vertices.capacity() + m_indices.capacity() * sizeof( uint16_t ) );
    }
    void LockMesh( int vertices, int indices, MeshDesc_t &desc ) override
    {
        CheckIdle();
        g_pShaderUtil->SyncMatrices();
        if ( m_drawn )
        {
            m_vertexCount = m_indexCount = 0;
            m_drawn = false;
        }
        if ( !m_stride || vertices < 0 || indices < 0 || vertices > Capacity() - m_vertexCount ||
             indices > INDEX_BUFFER_SIZE - m_indexCount )
        {
            Error( "DX11: dynamic mesh lock out of range (%d vertices, %d indices).\n", vertices, indices );
            return;
        }
        m_vertices.resize( size_t( m_vertexCount + vertices ) * m_stride );
        m_indices.resize( m_indexCount + indices );
        desc = {};
        m_suppressed = Api().IsDeactivated();
        if ( vertices && !m_suppressed )
        {
            ComputeVertexDesc( m_vertices.data() + size_t( m_vertexCount ) * m_stride, m_format, desc );
            desc.m_nFirstVertex = m_vertexCount;
        }
        else
        {
            ComputeVertexDesc( nullptr, 0, desc );
            desc.m_nFirstVertex = 0;
        }
        const bool writeIndices = indices && !m_suppressed;
        desc.m_nFirstIndex = writeIndices ? m_indexCount : 0;
        desc.m_pIndices = writeIndices ? m_indices.data() + m_indexCount : m_scratchIndices;
        desc.m_nIndexSize = writeIndices ? 1 : 0;
        m_locked = true;
    }
    void UnlockMesh( int vertices, int indices, MeshDesc_t & ) override
    {
        if ( !m_locked || vertices < 0 || indices < 0 ||
             size_t( vertices ) > m_vertices.size() / m_stride - m_vertexCount ||
             size_t( indices ) > m_indices.size() - m_indexCount )
        {
            Error( "DX11: dynamic mesh unlock exceeds reservation.\n" );
            return;
        }
        if ( m_suppressed )
        {
            vertices = indices = 0;
            m_vertexCount = m_indexCount = 0;
        }
        m_vertexCount += vertices;
        m_indexCount += indices;
        m_vertices.resize( size_t( m_vertexCount ) * m_stride );
        m_indices.resize( m_indexCount );
        m_locked = false;
    }
    void DrawRange( int first, int count, const Vector4D *modulation )
    {
        CheckIdle();
        m_drawn = true;
        if ( !g_pShaderUtil->OnDrawMesh( this, first, count ) || !m_vertexCount || !m_indexCount ) return;
        if ( first == -1 || !count )
        {
            first = 0;
            count = m_indexCount;
        }
        m_drawing = true;
        const MeshUpload upload{ std::as_bytes( std::span( m_vertices ) ), m_indices, uint32_t( m_stride ) };
        const SourceMeshDraw draw{ uint32_t( m_type ), 0, first, m_vertexCount, count, 1 };
        Api().DrawDynamicMesh( draw, upload, m_format, modulation );
        m_drawing = false;
    }
    void Draw( int first, int count ) override { DrawRange( first, count, nullptr ); }
    void DrawModulated( const Vector4D &value, int first, int count ) override { DrawRange( first, count, &value ); }
    void Draw( CPrimList *, int ) override { Missing( "primitive lists" ); }
    void SetColorMesh( IMesh *mesh, int ) override { if ( mesh ) Missing( "color streams" ); }
    void SetFlexMesh( IMesh *mesh, int ) override { if ( mesh ) Missing( "flex streams" ); }
    void DisableFlexMesh() override { SetFlexMesh( nullptr, 0 ); }
    void BeginCastBuffer( VertexFormat_t ) override { Missing( "vertex casts" ); }
    void BeginCastBuffer( MaterialIndexFormat_t ) override { Missing( "index casts" ); }
    void EndCastBuffer() override { Missing( "buffer casts" ); }
    int GetRoomRemaining() const override { Missing( "separate buffer capacity" ); return 0; }
    bool Lock( int, bool, VertexDesc_t & ) override { Missing( "separate vertex locks" ); return false; }
    bool Lock( int, bool, IndexDesc_t & ) override { Missing( "separate index locks" ); return false; }
    void Unlock( int, VertexDesc_t & ) override { Missing( "separate vertex unlocks" ); }
    void Unlock( int, IndexDesc_t & ) override { Missing( "separate index unlocks" ); }
    void ModifyBegin( bool, int, int, IndexDesc_t & ) override { Missing( "index edits" ); }
    void ModifyEnd( IndexDesc_t & ) override { Missing( "index edits" ); }
    void ModifyBegin( int, int, int, int, MeshDesc_t & ) override { Missing( "mesh edits" ); }
    void ModifyBeginEx( bool, int, int, int, int, MeshDesc_t & ) override { Missing( "mesh edits" ); }
    void ModifyEnd( MeshDesc_t & ) override { Missing( "mesh edits" ); }
    void CopyToMeshBuilder( int, int, int, int, int, CMeshBuilder & ) override { Missing( "temporary mesh copies" ); }
    void Spew( int, const IndexDesc_t & ) override { Missing( "index dump" ); }
    void Spew( int, const VertexDesc_t & ) override { Missing( "vertex dump" ); }
    void Spew( int, int, const MeshDesc_t & ) override { Missing( "mesh dump" ); }
    void ValidateData( int count, const VertexDesc_t &desc ) override
    {
        if ( count < 0 || ( count && !m_suppressed && ( !desc.m_pPosition || desc.m_ActualVertexSize != m_stride ) ) )
            Error( "DX11: invalid dynamic vertex description.\n" );
    }
    void ValidateData( int count, const IndexDesc_t &desc ) override
    {
        if ( count < 0 || ( count && !m_suppressed && ( !desc.m_pIndices || desc.m_nIndexSize != 1 ) ) )
            Error( "DX11: invalid dynamic index description.\n" );
    }
    void ValidateData( int vertices, int indices, const MeshDesc_t &desc ) override
    {
        ValidateData( vertices, static_cast<const VertexDesc_t &>( desc ) );
        ValidateData( indices, static_cast<const IndexDesc_t &>( desc ) );
    }
};
DynamicMesh mesh;
}

IMesh *NativeDeviceBase::GetDynamicMesh( IMaterial *material, int bones, bool buffered, IMesh *vb, IMesh *ib )
{
    return GetDynamicMeshEx( material, 0, bones, buffered, vb, ib );
}

IMesh *NativeDeviceBase::GetDynamicMeshEx( IMaterial *material, VertexFormat_t format, int bones,
                                          bool, IMesh *vb, IMesh *ib )
{
    if ( !format && material ) format = material->GetVertexFormat() & ~VERTEX_FORMAT_COMPRESSED;
    format &= ~VERTEX_COLOR_STREAM_1;
    const bool unsupported = bones || NumBoneWeights( format ) || vb || ib || IsInSelectionMode() ||
                             ( format & ( VERTEX_FORMAT_COMPRESSED | VERTEX_BONE_INDEX ) );
    const int stride = unsupported ? 0 : Stride( format );
    if ( !stride )
    {
        Error( "DX11: unsupported dynamic mesh layout, override or selection mode.\n" );
        return nullptr;
    }
    mesh.Configure( format, stride );
    return &mesh;
}

void NativeDeviceBase::ComputeVertexDescription( unsigned char *data, VertexFormat_t format, MeshDesc_t &desc ) const
{
    if ( !ValidLayout( format ) )
    {
        Error( "DX11: invalid vertex layout.\n" );
        return;
    }
    ComputeVertexDesc( data, format, desc );
}

int NativeDeviceBase::GetCurrentDynamicVBSize()
{
    return m_exitingLevel ? DYNAMIC_VERTEX_BUFFER_MEMORY_SMALL : DYNAMIC_VERTEX_BUFFER_MEMORY;
}

int NativeDeviceBase::GetMaxVerticesToRender( IMaterial *material )
{
    const int stride = material ? Stride( material->GetVertexFormat() & ~VERTEX_FORMAT_COMPRESSED ) : 0;
    return stride ? VertexCapacity( GetCurrentDynamicVBSize(), stride ) : 65535;
}

int NativeDeviceBase::GetMaxIndicesToRender() { return INDEX_BUFFER_SIZE; }

void NativeDeviceBase::GetMaxToRender( IMesh *input, bool untilFlush, int *vertices, int *indices )
{
    *vertices = input == &mesh ? mesh.Capacity() : input ? 65535 : 0;
    *indices = input && input != &mesh ? 65535 : INDEX_BUFFER_SIZE;
    if ( input != &mesh ) return;
    if ( !mesh.GetVertexFormat() ) *indices = 0;
    else if ( untilFlush ) mesh.Remaining( *vertices, *indices );
}

void NativeDeviceBase::DestroyVertexBuffers( bool exitingLevel )
{
    mesh.Release();
    MeshBuffers().ReleaseBindings( Context() );
    m_exitingLevel = exitingLevel;
}

void NativeDeviceBase::DrawDynamicMesh( const SourceMeshDraw &draw, const MeshUpload &upload,
                                        VertexFormat_t format, const Vector4D *modulation )
{
    if ( !m_material || IsDeactivated() )
    {
        if ( !m_material ) Warning( "DX11: dynamic mesh has no bound material.\n" );
        return;
    }
    MeshInstanceData_t instance{};
    auto &color = instance.m_DiffuseModulation;
    m_material->GetColorModulation( &color[0], &color[1], &color[2] );
    color[3] = m_material->GetAlphaModulation();
    if ( modulation ) color *= *modulation;
    float model[16];
    GetMatrix( MATERIAL_MODEL, model );
    matrix3x4_t pose;
    for ( int row = 0; row < 3; ++row )
        for ( int col = 0; col < 4; ++col ) pose[row][col] = model[4 * col + row];
    instance.m_nBoneCount = 1;
    instance.m_pPoseToWorld = &pose;
    DrawMesh( draw, upload, format, instance );
}
}
