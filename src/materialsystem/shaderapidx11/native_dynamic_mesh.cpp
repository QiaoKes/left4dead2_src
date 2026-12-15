#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include "native_static_mesh.h"
#include "native_device.h"
#include "native_device_base.h"
#include "../shaderapidx9/hardwareconfig.h"
#include "../shaderapidx9/meshbase.h"
#include "materialsystem/ishader.h"
#include "../imaterialinternal.h"

namespace DX11
{
namespace
{
SourceMesh mesh( true ), flex( true );

// CMeshMgr::FillEmptyColorBuffer initializes every D3DCOLOR to zero.
// Size once for the whole batch, keeping each span valid across all passes.
void SetAuxiliaryStreams( MeshSubmission *batch, int count, IMaterial *material,
                          std::vector<uint32_t> &emptyColors )
{
    auto *internal = static_cast<IMaterialInternal *>( material );
    const bool useColor = ( material->GetVertexFormat() & VERTEX_COLOR_STREAM_1 ) != 0;
    const bool vertexID = internal->IsUsingVertexID();
    size_t size = 0;
    for ( int i = 0; i < count; ++i )
    {
        auto &item = batch[i];
        item.upload.vertexID = vertexID;
        if ( useColor && item.upload.color.vertices.empty() && !item.upload.color.stride )
            size = (std::max)( size, size_t( item.upload.minVertex ) + item.draw.vertexCount + item.draw.vertexBase );
    }
    if ( !size ) return;
    emptyColors.resize( size );
    for ( int i = 0; i < count; ++i )
    {
        auto &color = batch[i].upload.color;
        if ( color.vertices.empty() && !color.stride )
            color = { std::as_bytes( std::span( emptyColors ) ), 4, VERTEX_SPECULAR, 0 };
    }
}
}

IMesh *NativeDeviceBase::GetDynamicMesh( IMaterial *material, int bones, bool buffered, IMesh *vb, IMesh *ib )
{
    return GetDynamicMeshEx( material, 0, bones, buffered, vb, ib );
}

IMesh *NativeDeviceBase::GetDynamicMeshEx( IMaterial *material, VertexFormat_t format, int bones,
                                          bool, IMesh *vb, IMesh *ib )
{
    if ( vb ) format = vb->GetVertexFormat();
    else
    {
        if ( format ) bones = (std::max)( bones, int( NumBoneWeights( format ) ) );
        else if ( material ) format = material->GetVertexFormat();
        format &= ~( VERTEX_FORMAT_COMPRESSED | VERTEX_COLOR_STREAM_1 | VERTEX_BONE_WEIGHT_MASK );
        if ( bones > 0 ) format |= VERTEX_BONEWEIGHT( 2 ) | VERTEX_BONE_INDEX;
    }
    if ( IsInSelectionMode() || !Stride( format ) )
    {
        Error( "DX11: unsupported dynamic mesh layout or selection mode.\n" );
        return nullptr;
    }
    mesh.Configure( format, static_cast<SourceMesh *>( vb ), static_cast<SourceMesh *>( ib ) );
    return &mesh;
}

IMesh *NativeDeviceBase::GetFlexMesh()
{
    VertexFormat_t format = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_FORMAT_USE_EXACT_FORMAT;
    if ( g_pHardwareConfig->GetDXSupportLevel() >= 92 ) format |= VERTEX_WRINKLE;
    flex.Configure( format, nullptr, nullptr );
    return &flex;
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
    if ( input == &mesh || input == &flex )
    {
        static_cast<SourceMesh *>( input )->Limits( untilFlush, *vertices, *indices );
        if ( input == &flex ) *indices = 0;
        return;
    }
    *vertices = input ? 65535 : 0;
    *indices = input ? 65535 : INDEX_BUFFER_SIZE;
}

void DiscardDynamicRanges()
{
    mesh.Discard();
    flex.Discard();
    ReleaseStreams( true );
}

void NativeDeviceBase::DestroyVertexBuffers( bool exitingLevel )
{
    mesh.Release();
    flex.Release();
    ReleaseStreams( false );
    MeshBuffers().ReleaseBindings( Context() );
    m_exitingLevel = exitingLevel;
}

void NativeDeviceBase::DrawDynamicMesh( const SourceMeshDraw &draw, const MeshUpload &upload,
                                        VertexFormat_t format, const Vector4D *modulation )
{
    MeshSubmission item{ draw, upload, format, nullptr };
    DrawPrimitiveLists( &item, 1, modulation );
}

void NativeDeviceBase::DrawPrimitiveLists( MeshSubmission *batch, int count, const Vector4D *modulation )
{
    if ( IsDeactivated() || count <= 0 ) return;
    if ( !m_material )
    {
        Warning( "DX11: mesh has no bound material.\n" );
        return;
    }
    MeshInstanceData_t instance{};
    if ( batch->instance )
    {
        instance.m_pColorBuffer = batch->instance->m_pColorBuffer;
        instance.m_nColorVertexOffsetInBytes = batch->instance->m_nColorVertexOffsetInBytes;
    }
    auto &color = instance.m_DiffuseModulation;
    m_material->GetColorModulation( &color[0], &color[1], &color[2] );
    color[3] = m_material->GetAlphaModulation();
    if ( modulation ) color *= *modulation;
    FillMatrixInstance( instance );
    instance.m_pLightingState = &m_lighting;
    const bool hasFlex = !batch->upload.flex.vertices.empty();
    const float scale[] = { hasFlex ? 1.f : 0.f,
        hasFlex && g_pHardwareConfig->GetDXSupportLevel() >= 92 ? 1.f : 0.f, 0, 0 };
    SetVertexShaderConstant( VERTEX_SHADER_FLEXSCALE, scale );
    for ( int i = 0; i < count; ++i ) batch[i].instance = &instance;
    std::vector<uint32_t> emptyColors;
    SetAuxiliaryStreams( batch, count, m_material, emptyColors );
    DrawMeshBatch( batch, count, false );
}

void NativeDeviceBase::DrawInstances( int count, const MeshInstanceData_t *instances )
{
    if ( !count || IsDeactivated() ) return;
    if ( count < 0 || !instances || !m_material || IsInSelectionMode() )
    {
        Warning( "DX11: invalid instance batch, material or selection mode.\n" );
        return;
    }
    std::vector<MeshSubmission> batch;
    batch.reserve( count );
    for ( int i = 0; i < count; ++i )
    {
        const auto &instance = instances[i];
        const auto *vb = static_cast<const SourceMesh *>( instance.m_pVertexBuffer );
        const auto *ib = static_cast<const SourceMesh *>( instance.m_pIndexBuffer );
        const auto *color = static_cast<const SourceMesh *>( instance.m_pColorBuffer );
        if ( !vb || !ib || instance.m_nVertexOffsetInBytes < 0 || ( color && instance.m_nColorVertexOffsetInBytes < 0 ) )
        {
            Warning( "DX11: missing buffer or invalid byte offset in instance %d.\n", i );
            return;
        }
        const auto stream = vb->Vertices().Stream( instance.m_nVertexOffsetInBytes );
        if ( !stream.stride || stream.offset >= stream.vertices.size() ||
             ( i && CompressionType( batch.front().format ) != CompressionType( stream.format ) ) )
        {
            Warning( "DX11: invalid stream or inconsistent compression in instance %d.\n", i );
            return;
        }
        MeshUpload upload{ stream.vertices.subspan( stream.offset ), {}, stream.stride };
        upload.vertexRevision = stream.revision;
        ib->Indices().Bind( upload );
        if ( color ) upload.color = color->Vertices().Stream( instance.m_nColorVertexOffsetInBytes );
        SourceMeshDraw draw{ uint32_t( instance.m_nPrimType ), 0, instance.m_nIndexOffset,
                             int( upload.vertices.size() / stream.stride ), instance.m_nIndexCount, 1 };
        batch.push_back( { draw, upload, stream.format, &instance } );
    }
    const float scale[4]{};
    SetVertexShaderConstant( VERTEX_SHADER_FLEXSCALE, scale );
    std::vector<uint32_t> emptyColors;
    SetAuxiliaryStreams( batch.data(), count, m_material, emptyColors );
    DrawMeshBatch( batch.data(), count, true );
}
}
