#pragma once
#include <memory>
#include <vector>
#include "native_mesh.h"
#include "native_stream.h"
#include "materialsystem/imesh.h"

namespace DX11
{
bool ValidLayout( VertexFormat_t format );
int Stride( VertexFormat_t format );

struct VertexStorage
{
    VertexFormat_t format = 0, separate = 0;
    int stride = 0;
    uint64_t revision = 0, expandedRevision = 0;
    std::vector<unsigned char> bytes;
    std::vector<unsigned char> expanded;
    MeshStream Stream( unsigned offset = 0 );

    void FinishMeshWrite( bool dynamic, bool suppressed, int endVertex, uint64_t nextRevision )
    {
        // 491f7e1 l_studio.cpp:4130-4157 copies the complete color mesh
        // through Specular()/Normal() without advancing CVertexBuilder.
        // Static VertexCount() (meshdx8.cpp:3134) is the VB allocation.
        // Only dynamic meshes trim their reserved tail to the cursor.
        if ( dynamic || suppressed ) bytes.resize( size_t( endVertex ) * stride );
        revision = nextRevision;
    }
};

struct IndexStorage
{
    MaterialIndexFormat_t format = MATERIAL_INDEX_FORMAT_16BIT;
    uint64_t revision = 0;
    std::vector<uint16_t> indices16;
    std::vector<uint32_t> indices32;
    int Size() const { return format == MATERIAL_INDEX_FORMAT_32BIT ? 4 : 2; }
    int Count() const { return int( Size() == 4 ? indices32.size() : indices16.size() ); }
    void Resize( int count );
    void Describe( int first, IndexDesc_t &desc );
    void Bind( MeshUpload &upload, int byteOffset = 0 ) const;
};

class SourceMesh final : public IMesh
{
public:
    enum class Role { Mesh, Vertex, Index };
    explicit SourceMesh( bool dynamic, Role role = Role::Mesh, int bytes = 0 );
    SourceMesh( const SourceMesh & ) = delete;
    SourceMesh &operator=( const SourceMesh & ) = delete;
    void Configure( VertexFormat_t format, SourceMesh *vb, SourceMesh *ib, VertexFormat_t separate = 0 );
    void SetIndexFormat( MaterialIndexFormat_t format ) { m_ib->format = format; }
    void Release();
    void Discard();
    void Limits( bool untilFlush, int &vertices, int &indices ) const;
    VertexStorage &Vertices() const { return *m_vb; }
    IndexStorage &Indices() const { return *m_ib; }
    Role BufferRole() const { return m_role; }

    int VertexCount() const override;
    int IndexCount() const override;
    VertexFormat_t GetVertexFormat() const override;
    MaterialIndexFormat_t IndexFormat() const override { return m_ib->format; }
    bool IsDynamic() const override { return m_dynamic; }
    IMesh *GetMesh() override { return m_role == Role::Mesh ? this : nullptr; }
    void SetPrimitiveType( MaterialPrimitiveType_t type ) override;
    void SetColorMesh( IMesh *mesh, int offset ) override;
    void SetFlexMesh( IMesh *mesh, int offset ) override;
    void DisableFlexMesh() override { SetFlexMesh( nullptr, 0 ); }
    void MarkAsDrawn() override { m_drawn = true; }
    void Draw( int first, int count ) override;
    void DrawModulated( const Vector4D &modulation, int first, int count ) override;
    void Draw( CPrimList *lists, int count ) override;
    void LockMesh( int vertices, int indices, MeshDesc_t &desc ) override;
    void UnlockMesh( int vertices, int indices, MeshDesc_t &desc ) override;
    void ModifyBegin( int first, int vertices, int start, int indices, MeshDesc_t &desc ) override;
    void ModifyBeginEx( bool readOnly, int first, int vertices, int start, int indices, MeshDesc_t &desc ) override;
    void ModifyEnd( MeshDesc_t &desc ) override;
    void CopyToMeshBuilder( int first, int vertices, int start, int indices, int offset, CMeshBuilder &builder ) override;
    void BeginCastBuffer( VertexFormat_t format ) override;
    void BeginCastBuffer( MaterialIndexFormat_t format ) override;
    void EndCastBuffer() override;
    int GetRoomRemaining() const override;
    bool Lock( int count, bool append, VertexDesc_t &desc ) override;
    bool Lock( int count, bool append, IndexDesc_t &desc ) override;
    void Unlock( int count, VertexDesc_t &desc ) override;
    void Unlock( int count, IndexDesc_t &desc ) override;
    void ModifyBegin( bool readOnly, int start, int count, IndexDesc_t &desc ) override;
    void ModifyEnd( IndexDesc_t &desc ) override;
    void ValidateData( int count, const VertexDesc_t &desc ) override;
    void ValidateData( int count, const IndexDesc_t &desc ) override;
    void ValidateData( int vertices, int indices, const MeshDesc_t &desc ) override;
    void Spew( int count, const VertexDesc_t &desc ) override;
    void Spew( int count, const IndexDesc_t &desc ) override;
    void Spew( int vertices, int indices, const MeshDesc_t &desc ) override;

private:
    void CheckIdle() const;
    uint64_t NewRevision() const;
    void DrawRanges( const CPrimList *lists, int count, const Vector4D *modulation );
    void Describe( int first, int vertices, int start, int indices, MeshDesc_t &desc );
    int RecordSize() const { return m_role == Role::Vertex ? m_vb->stride : m_ib->Size(); }
    // Overrides take references to the buffers at bind time, even when
    // BindBatch supplies the dynamic mesh itself as its own index override.
    std::shared_ptr<VertexStorage> m_vb, m_flex;
    std::weak_ptr<VertexStorage> m_color;
    const IVertexBuffer *m_colorBuffer = nullptr;
    std::shared_ptr<IndexStorage> m_ib;
    unsigned m_colorOffset = 0, m_flexOffset = 0;
    StreamCursor m_cursor;
    Role m_role;
    MaterialPrimitiveType_t m_type = MATERIAL_TRIANGLES;
    bool m_dynamic, m_overrideVB = false, m_overrideIB = false;
    bool m_drawn = false, m_locked = false, m_drawing = false, m_suppressed = false;
    bool m_castEnded = false;
    int m_firstVertex = 0, m_firstIndex = 0;
    alignas(4) uint16_t m_scratch[12]{};
};

void UnbindStreams( SourceMesh *buffer );
void ReleaseStreams( bool discardOnly );
}
