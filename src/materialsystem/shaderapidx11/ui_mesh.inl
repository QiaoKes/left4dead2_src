// CMeshBuilder writes Source descriptor streams. Only the immediate thread
// owns the scratch meshes. Static meshes retain CPU data across map batches.
void UISubmitWorld( IMaterial *, bool, const DX11::WorldVertex *, unsigned, const unsigned short *, unsigned );
void UISubmitModel( IMaterial *, const DX11::ModelVertex *, unsigned, const unsigned short *, unsigned );

IMaterial *s_meshMaterial = nullptr;
const MeshInstanceData_t *s_boundModelColors = nullptr;
float s_meshModulation[4] = { 1, 1, 1, 1 };

void UIBindMaterial( IMaterial *material )
{
    s_meshMaterial = material;
}

enum class MeshLayout { UI, World, Model };

unsigned StudioEyeMode( const char *shader )
{
    if ( !V_stricmp( shader, "Eyes" ) || !V_stricmp( shader, "Eyes_dx9" ) ) return 1;
    if ( !V_stricmp( shader, "EyeRefract" ) || !V_stricmp( shader, "EyeRefract_dx9" ) ) return 2;
    return 0;
}

MeshLayout MaterialLayout( IMaterial *material )
{
    if ( material && !V_stricmp( material->GetName(), "dev/glow_color" ) )
        return MeshLayout::Model;
    const char *shader = material ? material->GetShaderName() : "";
    // StudioRender names its overrides __DepthWrite[alpha][nocull][sway].
    // The world renderer uses the same shader with only the first two bits.
    if ( s_projectorDepthPass && !V_stricmp( shader, "DepthWrite" ) &&
         !V_strnicmp( material->GetName(), "__DepthWrite", 12 ) && V_strlen( material->GetName() ) == 15 )
        return MeshLayout::Model;
    if ( !V_stricmp( shader, "LightmappedGeneric" ) || !V_stricmp( shader, "LightmappedGeneric_DX9" ) ||
         !V_stricmp( shader, "WorldVertexTransition" ) || !V_stricmp( shader, "WorldVertexTransition_DX9" ) )
        return MeshLayout::World;
    if ( !V_stricmp( shader, "VertexLitGeneric" ) || !V_stricmp( shader, "VertexLitGeneric_DX9" ) ||
         !V_stricmp( shader, "Infected" ) || StudioEyeMode( shader ) )
        return MeshLayout::Model;
    return MeshLayout::UI;
}

// FastVertexSSE streams the first 48 bytes in three aligned writes. Keep
// tangent data separate from the palette, which hardware skinning also needs.
struct alignas( 16 ) StudioInput
{
    float position[3], normal[3], uv[2], tangent[4];
    float weights[2] = { 1, 0 };
    unsigned char bones[4] = {};
    unsigned color = ~0u;
};
static_assert( offsetof( StudioInput, weights ) == sizeof( ModelVertexDX8_t ) );

unsigned MeshColor( unsigned c )
{
#ifdef OPENGL_SWAP_COLORS
    return c;
#else
    // Source's PC Color4ub writes BGRA. The DX11 layout uses RGBA8.
    return ( c & 0xff00ff00u ) | ( ( c & 0xffu ) << 16 ) | ( ( c >> 16 ) & 0xffu );
#endif
}

// Only SplineRope supplies four float4 control streams. Expand its dynamic
// ribbons once per lock so ordinary UI vertices keep their compact stride.
struct RopeControls { float point[4][4]; };

// Source emits the particle center four times. Keep the sheet rectangles
// separate from the GPU vertices until the material's orientation is known.
struct SpriteControls { float tex[8][4]; };

// The immediate mesh allocates a separate control stream for sprites and
// ropes. Account for both writes when callers split dynamic batches.
int DynamicVertexBytes( MeshLayout layout, IMaterial *material )
{
    if ( layout == MeshLayout::World ) return sizeof( DX11::WorldVertex );
    if ( layout == MeshLayout::Model ) return sizeof( StudioInput );
    int bytes = sizeof( DX11::Vertex );
    if ( material && !V_stricmp( material->GetShaderName(), "SpriteCard" ) && material->IsSpriteCard() )
        bytes += sizeof( SpriteControls );
    else if ( material && !V_stricmp( material->GetShaderName(), "SplineRope" ) )
        bytes += sizeof( RopeControls );
    return bytes;
}

void ExpandSpriteCards( IMaterial *material, DX11::Vertex *vertices, const SpriteControls *controls, int count )
{
    const auto &view = s_uiTransform.current[MATERIAL_VIEW];
    Vector eye;
    SceneCamera( eye.Base() );
    const int orientation = clamp( int( UIFloat( material, "$orientation", 0 ) ), 0, 3 );
    const bool dual = orientation != 3 && !UIFloat( material, "$perparticleoutline", 0 ) &&
        UIFloat( material, "$dualsequence", 0 ) != 0;
    static bool reported[2]{};
    if ( !reported[dual] && CommandLine()->FindParm( "-dx11stats" ) )
    {
        Msg( "DX11: packed SpriteCard %s vertices=%d orientation=%d dual=%d blend=%g\n",
             material->GetName(), count, orientation, int( dual ), controls[0].tex[2][0] );
        reported[dual] = true;
    }
    const float zoom = MAX( 1.f, UIFloat( material, "$zoomanimateseq2", 1 ) );
    const float zoomStep = 0.5f * ( 1.f - 1.f / zoom );
    const float minSize = UIFloat( material, "$minsize", 0 ), maxSize = UIFloat( material, "$maxsize", 20 );
    const float start = UIFloat( material, "$startfadesize", 10 ), end = UIFloat( material, "$endfadesize", 20 );
    const float farEnd = UIFloat( material, "$maxdistance", 100000 );
    const float farStart = MAX( 1.f, farEnd - UIFloat( material, "$farfadeinterval", 400 ) );
    float crop[2] = { 1, 1 };
    if ( auto *v = UIParameter( material, "$cropfactor" ); v && v->GetType() == MATERIAL_VAR_TYPE_VECTOR )
        v->GetVecValue( crop, 2 );
    VMatrix basis;
    basis.Identity();
    if ( orientation == 2 )
        if ( auto *v = UIParameter( material, "$orientationmatrix" ); v && v->GetType() == MATERIAL_VAR_TYPE_MATRIX )
            basis = v->GetMatrixValue();

    for ( int i = 0; i < count; i += 4 )
    {
        const auto &t = controls[i].tex;
        const auto &pos = vertices[i].position;
        const Vector center( pos[0], pos[1], pos[2] );
        const Vector ray = center - eye;
        const float distance = ray.Length();
        float radius = MAX( t[2][2], minSize * distance );
        float fade = clamp( ( farEnd - distance ) / MAX( 1e-5f, farEnd - farStart ), 0.f, 1.f );
        if ( radius > start * distance )
            fade *= clamp( ( end * distance - radius ) / MAX( 1e-5f, ( end - start ) * distance ), 0.f, 1.f );
        radius = MIN( radius, maxSize * distance );
        float sr, cr, sy, cy;
        SinCos( t[2][1], &sr, &cr );
        SinCos( t[2][3], &sy, &cy );
        Vector right, up;
        if ( orientation == 0 )
        {
            for ( int j = 0; j < 3; ++j )
            {
                right[j] = -cy * view[j][0] + sy * view[j][2];
                up[j] = view[j][1];
            }
        }
        else if ( orientation == 2 )
        {
            for ( int j = 0; j < 3; ++j )
            {
                right[j] = basis[j][1];
                up[j] = basis[j][0];
            }
        }
        else
        {
            if ( orientation == 1 )
            {
                up.Init( 0, 0, 1 );
                CrossProduct( up, ray, right );
                VectorNormalize( right );
                right.Init( right.x * cy + right.y * sy, right.y * cy - right.x * sy, 0 );
            }
            else
            {
                const Vector normal( t[5][0], t[5][1], t[5][2] );
                CrossProduct( normal, fabsf( normal.z ) > 0.9f ? Vector( 1, 0, 0 ) : Vector( 0, 0, 1 ), up );
                VectorNormalize( up );
                CrossProduct( normal, up, right );
            }
            const float f = clamp( 2.f * distance / MAX( radius, 1e-5f ) - 1.f, 0.f, 1.f );
            fade *= f * f * ( 3.f - 2.f * f );
        }

        for ( int k = i; k < MIN( i + 4, count ); ++k )
        {
            auto &v = vertices[k];
            const auto &corner = controls[k].tex[3];
            const float dx = ( 2 * corner[0] - 1 ) * crop[0], dy = ( 2 * corner[1] - 1 ) * crop[1];
            const Vector world = center + radius * ( ( dx * cr + dy * sr ) * right + ( dy * cr - dx * sr ) * up );
            memcpy( v.position, world.Base(), sizeof( v.position ) );
            v.color = ( v.color & 0xffffffu ) | ( unsigned( ( v.color >> 24 ) * fade + 0.5f ) << 24 );
            for ( int j = 0; j < 2; ++j )
            {
                auto sheet = [&]( int stream, float scale ) {
                    const float u = ( corner[j] - 0.5f ) * scale + 0.5f;
                    return t[stream][j+2] + u * ( t[stream][j] - t[stream][j+2] );
                };
                v.uv[j] = sheet( 0, crop[j] );
                v.uv[j+2] = sheet( 1, crop[j] );
                v.particle[j] = sheet( 4, 1 );
                if ( dual )
                {
                    v.sequence[j] = sheet( 5, 1 - zoomStep * ( 1 + t[7][0] ) );
                    v.sequence[j+2] = sheet( 6, 1 - zoomStep * t[7][0] );
                }
            }
            v.particle[2] = t[2][0];
            v.particle[3] = dual ? t[7][0] : 0;
        }
    }
}

void ExpandRope( DX11::Vertex *vertices, const RopeControls *controls, int count )
{
    float eye[3];
    SceneCamera( eye );
    const auto &view = s_uiTransform.current[MATERIAL_VIEW];
    const auto &proj = s_uiTransform.current[MATERIAL_PROJECTION];
    static ConVarRef diameter( "rope_min_pixel_diameter", true );
    const float minimum = ( diameter.IsValid() ? diameter.GetFloat() : 2.f ) /
        MAX( 1.f, s_viewport.m_nWidth * fabsf( proj[0][0] ) );
    for ( int i = 0; i < count; ++i )
    {
        auto &v = vertices[i];
        const auto &p = controls[i].point;
        const float t = v.position[0], side = v.position[2];
        v.uv[0] = 1.f - side;
        v.uv[1] = v.position[1];
        float pos[4], tangent[4];
        for ( int j = 0; j < 4; ++j )
        {
            const float a = p[2][j] - p[0][j];
            const float b = 2*p[0][j] - 5*p[1][j] + 4*p[2][j] - p[3][j];
            const float c = -p[0][j] + 3*p[1][j] - 3*p[2][j] + p[3][j];
            pos[j] = p[1][j] + 0.5f*t*( a + t*( b + t*c ) );
            tangent[j] = a + t*( 2*b + 3*t*c );
        }
        const Vector ray( pos[0] - eye[0], pos[1] - eye[1], pos[2] - eye[2] );
        Vector offset;
        CrossProduct( ray, Vector( tangent[0], tangent[1], tangent[2] ), offset );
        VectorNormalize( offset );
        const float z = ray.x*view[0][2] + ray.y*view[1][2] + ray.z*view[2][2];
        const float width = MAX( pos[3], minimum * fabsf( z * proj[2][3] + proj[3][3] ) );
        for ( int j = 0; j < 3; ++j )
            v.position[j] = pos[j] + offset[j] * width * ( side - 0.5f );
    }
}

class CUIMesh final : public CEmptyMesh
{
public:
    explicit CUIMesh( bool dynamic = true, VertexFormat_t lighting = 0 ) : CEmptyMesh( dynamic ), m_lighting( lighting ) {}

    void Bind( IMaterial *material, MeshLayout layout, CUIMesh *vertices, CUIMesh *indices )
    {
        m_material = material;
        m_vertexSource = vertices ? vertices : this;
        m_indexSource = indices ? indices : this;
        m_layout = layout;
    }

    void SetColorMesh( IMesh *colors, int offset ) override
    {
        if ( g_pShaderUtil && g_pShaderUtil->OnSetColorMesh( this, colors, offset ) )
        {
            m_colors = colors;
            m_colorOffset = offset;
        }
    }

    void SetPrimitiveType( MaterialPrimitiveType_t type ) override { m_type = type; }
    int SourceVertexBytes() const
    {
        if ( m_vertexSource->m_lighting )
            return m_vertexSource->m_lighting == VERTEX_NORMAL ? 12 : 4;
        // A borrowed static stream can outlive its original material. Its
        // control data has already been expanded by UnlockMesh.
        return DynamicVertexBytes( m_vertexSource->m_layout,
                                   m_vertexSource->IsDynamic() ? m_vertexSource->m_material : nullptr );
    }
    int VertexCount() const override { return m_vertexSource->m_vertexCount; }
    int IndexCount() const override { return m_indexSource->m_indexCount; }
    MaterialIndexFormat_t IndexFormat() const override { return MATERIAL_INDEX_FORMAT_16BIT; }
    VertexFormat_t GetVertexFormat() const override
    {
        if ( m_lighting )
            return m_lighting;
        VertexFormat_t format = VERTEX_POSITION | VERTEX_COLOR | VERTEX_TEXCOORD_SIZE( 0, 2 );
        if ( m_vertexSource->m_layout == MeshLayout::World )
            format |= VERTEX_TEXCOORD_SIZE( 1, 2 ) | VERTEX_TEXCOORD_SIZE( 2, 2 );
        if ( m_vertexSource->m_layout == MeshLayout::Model )
            format |= VERTEX_NORMAL | VERTEX_BONE_INDEX | VERTEX_BONEWEIGHT( 2 ) | VERTEX_USERDATA_SIZE( 4 );
        return format;
    }

    void LockMesh( int vertices, int indices, MeshDesc_t &desc ) override
    {
        // Preserve the zero-stride sinks for attributes unused by this layout.
        desc = {};
        CEmptyMesh::LockMesh( vertices, indices, desc );
        desc.m_pWrinkle = desc.m_pNormal;
        desc.m_pSpecular = reinterpret_cast<unsigned char *>( desc.m_pNormal );
        desc.m_CompressionType = VERTEX_COMPRESSION_NONE;
        m_gpuVertices.Reset();
        InvalidateIndices();
        m_vertexCount = m_indexCount = 0;
        // StaticPropColorMeshCallback copies a whole VHV stream in one write.
        // The normal/specular zero-stride sinks cannot hold that payload.
        if ( m_lighting )
        {
            const int stride = m_lighting == VERTEX_NORMAL ? 12 : 4;
            if ( vertices <= 0 || vertices > INT_MAX / stride )
                return;
            m_lightData.SetCount( vertices * stride / 4 );
            desc.m_ActualVertexSize = stride;
            if ( m_lighting == VERTEX_NORMAL )
            {
                desc.m_pNormal = reinterpret_cast<float *>( m_lightData.Base() );
                desc.m_VertexSize_Normal = stride;
            }
            else
            {
                desc.m_pSpecular = reinterpret_cast<unsigned char *>( m_lightData.Base() );
                desc.m_VertexSize_Specular = stride;
            }
            m_vertexCount = vertices;
            return;
        }
        if ( vertices < 0 || vertices > 65536 || indices < -1 || indices > INT_MAX / 6 )
            return;

        if ( vertices > 0 && m_vertexSource == this )
        {
            switch ( m_layout )
            {
            case MeshLayout::UI:
                m_vertices.SetCount( vertices );
                for ( int i = 0; i < vertices; ++i )
                    m_vertices[i] = { {}, {}, ~0u };
                SetBasicStreams( desc, m_vertices[0] );
                m_rope.RemoveAll();
                m_sprites.RemoveAll();
                if ( m_material && !V_stricmp( m_material->GetShaderName(), "SpriteCard" ) &&
                     m_material->IsSpriteCard() )
                {
                    m_sprites.SetCount( vertices );
                    memset( m_sprites.Base(), 0, vertices * sizeof( SpriteControls ) );
                    const int streams = UIFloat( m_material, "$orientation", 0 ) == 3 ||
                        UIFloat( m_material, "$perparticleoutline", 0 ) ? 6 :
                        UIFloat( m_material, "$dualsequence", 0 ) ? 8 : 5;
                    for ( int stream = 0; stream < streams; ++stream )
                    {
                        desc.m_pTexCoord[stream] = m_sprites[0].tex[stream];
                        desc.m_VertexSize_TexCoord[stream] = sizeof( SpriteControls );
                    }
                }
                if ( m_material && !V_stricmp( m_material->GetShaderName(), "SplineRope" ) )
                {
                    m_rope.SetCount( vertices );
                    for ( int stream = 0; stream < 4; ++stream )
                    {
                        desc.m_pTexCoord[stream] = m_rope[0].point[stream];
                        desc.m_VertexSize_TexCoord[stream] = sizeof( RopeControls );
                    }
                }
                break;
            case MeshLayout::World:
                m_world.SetCount( vertices );
                for ( int i = 0; i < vertices; ++i )
                    m_world[i] = {};
                SetBasicStreams( desc, m_world[0] );
                desc.m_pTexCoord[1] = m_world[0].lightmapUV;
                desc.m_pTexCoord[2] = m_world[0].bumpUV;
                desc.m_VertexSize_TexCoord[2] = sizeof( DX11::WorldVertex );
                desc.m_VertexSize_TexCoord[1] = sizeof( DX11::WorldVertex );
                break;
            case MeshLayout::Model:
                m_studio.SetCount( vertices );
                for ( int i = 0; i < vertices; ++i )
                    m_studio[i] = {};
                SetBasicStreams( desc, m_studio[0] );
                desc.m_pNormal = m_studio[0].normal;
                desc.m_pUserData = m_studio[0].tangent;
                desc.m_pBoneWeight = m_studio[0].weights;
                desc.m_pBoneMatrixIndex = m_studio[0].bones;
                desc.m_NumBoneWeights = 2;
                desc.m_VertexSize_Normal = desc.m_VertexSize_UserData =
                    desc.m_VertexSize_BoneWeight = desc.m_VertexSize_BoneMatrixIndex = sizeof( StudioInput );
                break;
            }
        }
        if ( indices > 0 && m_indexSource == this )
        {
            m_indices.SetCount( indices );
            // Displacements reserve the full range before tessellation.
            if ( !IsDynamic() )
                memset( m_indices.Base(), 0, indices * sizeof( unsigned short ) );
            desc.m_pIndices = m_indices.Base();
            desc.m_nIndexSize = 1;
        }
    }

    void UnlockMesh( int vertices, int indices, MeshDesc_t &desc ) override
    {
        if ( m_lighting )
            return;
        // BSP builds vertex-only meshes and per-frame index-only batches.
        // A clipped text batch may write fewer glyphs than it reserved.
        if ( desc.m_nIndexSize && indices > 0 && indices <= m_indices.Count() )
            m_indexCount = indices;
        if ( !desc.m_ActualVertexSize || vertices <= 0 )
            return;

        if ( m_layout == MeshLayout::UI && vertices <= m_vertices.Count() )
        {
            for ( int i = 0; i < vertices; ++i )
                m_vertices[i].color = MeshColor( m_vertices[i].color );
            if ( vertices <= m_rope.Count() )
                ExpandRope( m_vertices.Base(), m_rope.Base(), vertices );
            if ( vertices <= m_sprites.Count() )
                ExpandSpriteCards( m_material, m_vertices.Base(), m_sprites.Base(), vertices );
        }
        else if ( m_layout == MeshLayout::World && vertices <= m_world.Count() )
        {
            for ( int i = 0; i < vertices; ++i )
                m_world[i].color = MeshColor( m_world[i].color );
        }
        else if ( m_layout == MeshLayout::Model && vertices <= m_studio.Count() )
        {
            m_model.SetCount( vertices );
            for ( int i = 0; i < vertices; ++i )
            {
                const auto &src = m_studio[i];
                auto &dst = m_model[i];
                memcpy( dst.position, src.position, sizeof( dst.position ) );
                memcpy( dst.normal, src.normal, sizeof( dst.normal ) );
                memcpy( dst.tangent, src.tangent, sizeof( dst.tangent ) );
                memcpy( dst.uv, src.uv, sizeof( dst.uv ) );
                memcpy( dst.weights, src.weights, sizeof( dst.weights ) );
                memcpy( dst.bones, src.bones, sizeof( dst.bones ) );
                dst.color = MeshColor( src.color );
            }
            if ( !IsDynamic() )
                m_studio.Purge();
        }
        else
            return;
        m_vertexCount = vertices;
    }

    void ModifyBegin( int vertex, int vertices, int index, int indices, MeshDesc_t &desc ) override
    {
        ModifyBeginEx( false, vertex, vertices, index, indices, desc );
    }

    void ModifyBeginEx( bool, int vertex, int vertices, int index, int indices, MeshDesc_t &desc ) override
    {
        // Displacements populate vertices after allocation and rewrite the
        // tessellated indices independently, using absolute indices.
        desc = {};
        CEmptyMesh::LockMesh( 0, 0, desc );
        desc.m_pWrinkle = desc.m_pNormal;
        desc.m_pSpecular = reinterpret_cast<unsigned char *>( desc.m_pNormal );
        desc.m_CompressionType = VERTEX_COMPRESSION_NONE;
        m_modifyCount = 0;
        if ( vertices > 0 )
            m_gpuVertices.Reset();
        if ( indices > 0 )
            InvalidateIndices();
        if ( indices > 0 && index >= 0 && indices <= m_indexCount - index )
        {
            desc.m_pIndices = m_indices.Base() + index;
            desc.m_nIndexSize = 1;
            desc.m_nFirstIndex = index;
        }
        if ( vertices <= 0 || vertex < 0 || vertices > m_vertexCount - vertex )
            return;
        if ( m_lighting )
        {
            if ( m_lighting == VERTEX_NORMAL )
            {
                desc.m_pNormal = reinterpret_cast<float *>( m_lightData.Base() + 3 * vertex );
                desc.m_ActualVertexSize = desc.m_VertexSize_Normal = 12;
            }
            else
            {
                desc.m_pSpecular = reinterpret_cast<unsigned char *>( m_lightData.Base() + vertex );
                desc.m_ActualVertexSize = desc.m_VertexSize_Specular = 4;
            }
            return;
        }
        switch ( m_layout )
        {
        case MeshLayout::UI:
            SetBasicStreams( desc, m_vertices[vertex] );
            break;
        case MeshLayout::World:
            SetBasicStreams( desc, m_world[vertex] );
            desc.m_pTexCoord[1] = m_world[vertex].lightmapUV;
            desc.m_pTexCoord[2] = m_world[vertex].bumpUV;
            desc.m_VertexSize_TexCoord[2] = sizeof( DX11::WorldVertex );
            desc.m_VertexSize_TexCoord[1] = sizeof( DX11::WorldVertex );
            break;
        case MeshLayout::Model:
            SetBasicStreams( desc, m_model[vertex] );
            desc.m_pNormal = m_model[vertex].normal;
            desc.m_pUserData = m_model[vertex].tangent;
            desc.m_VertexSize_UserData = sizeof( DX11::ModelVertex );
            desc.m_pBoneWeight = m_model[vertex].weights;
            desc.m_pBoneMatrixIndex = m_model[vertex].bones;
            desc.m_VertexSize_Normal = desc.m_VertexSize_BoneWeight =
                desc.m_VertexSize_BoneMatrixIndex = sizeof( DX11::ModelVertex );
            break;
        }
        m_modifyCount = vertices;
        SwapModifyColors( desc );
    }

    void ModifyEnd( MeshDesc_t &desc ) override
    {
        SwapModifyColors( desc );
        m_modifyCount = 0;
    }

    // StudioRender submits strip offsets in indices and color offsets in bytes.
    // The instance borrows both streams and never edits the owning mesh.
    static bool SubmitInstance( const MeshInstanceData_t &instance )
    {
        auto *v = dynamic_cast<CUIMesh *>( const_cast<IVertexBuffer *>( instance.m_pVertexBuffer ) );
        auto *i = dynamic_cast<CUIMesh *>( const_cast<IIndexBuffer *>( instance.m_pIndexBuffer ) );
        if ( !v || !i || !s_meshMaterial || v->m_layout != MeshLayout::Model ||
             v->IsDynamic() || instance.m_nVertexOffsetInBytes != 0 ||
             instance.m_nIndexOffset < 0 || instance.m_nIndexCount <= 0 ||
             instance.m_nIndexCount > i->IndexCount() - instance.m_nIndexOffset ||
             MaterialLayout( s_meshMaterial ) != MeshLayout::Model )
            return false;

        static CUIMesh strip;
        strip.Bind( s_meshMaterial, MeshLayout::Model, v, i );
        strip.SetPrimitiveType( instance.m_nPrimType );
        float saved[4];
        memcpy( saved, s_meshModulation, sizeof( saved ) );
        memcpy( s_meshModulation, instance.m_DiffuseModulation.Base(), sizeof( saved ) );
        const auto savedStencil = s_stencil;
        if ( instance.m_pStencilState ) ApplyStencil( *instance.m_pStencilState );
        strip.Submit( instance.m_nIndexOffset, instance.m_nIndexCount );
        if ( instance.m_pStencilState ) ApplyStencil( savedStencil );
        memcpy( s_meshModulation, saved, sizeof( saved ) );
        return true;
    }

    static const unsigned *InstanceColors( const MeshInstanceData_t &instance, unsigned &count, unsigned &stride )
    {
        count = stride = 0;
        const auto *mesh = dynamic_cast<const CUIMesh *>( instance.m_pColorBuffer );
        const int offset = instance.m_nColorVertexOffsetInBytes;
        if ( !mesh || !mesh->m_lighting || offset < 0 || offset % 4 || offset / 4 >= mesh->m_lightData.Count() )
            return nullptr;
        stride = mesh->m_lighting == VERTEX_NORMAL ? 12 : 4;
        count = ( mesh->m_lightData.Count() - offset / 4 ) / ( stride / 4 );
        return mesh->m_lightData.Base() + offset / 4;
    }

    static DX11::StaticStream *InstanceColorStream( const MeshInstanceData_t &instance )
    {
        auto *mesh = dynamic_cast<CUIMesh *>( const_cast<IVertexBuffer *>( instance.m_pColorBuffer ) );
        if ( !mesh || !mesh->m_lighting || !mesh->m_lightData.Count() )
            return nullptr;
        auto &stream = mesh->m_gpuVertices;
        stream.base = mesh->m_lightData.Base();
        stream.size = mesh->m_lightData.Count() * sizeof( unsigned );
        return &stream;
    }

    void Draw( int first, int count ) override
    {
        if ( g_pShaderUtil && g_pShaderUtil->OnDrawMesh( this, first, count ) )
            Submit( first, count );
    }

    void DrawModulated( const Vector4D &value, int first, int count ) override
    {
        if ( !g_pShaderUtil || !g_pShaderUtil->OnDrawMeshModulated( this, value, first, count ) )
            return;
        memcpy( s_meshModulation, value.Base(), sizeof( s_meshModulation ) );
        Submit( first, count );
        for ( float &channel : s_meshModulation )
            channel = 1.f;
    }

    void Draw( CPrimList *lists, int count ) override
    {
        if ( !lists || !g_pShaderUtil || !g_pShaderUtil->OnDrawMesh( this, lists, count ) )
            return;
        for ( int i = 0; i < count; ++i )
            Submit( lists[i].m_FirstIndex, lists[i].m_NumIndices );
    }

private:
    void SwapModifyColors( const MeshDesc_t &desc ) const
    {
        for ( int i = 0; i < m_modifyCount; ++i )
        {
            auto *color = reinterpret_cast<unsigned *>( desc.m_pColor + i * desc.m_VertexSize_Color );
            *color = MeshColor( *color );
        }
    }

    template<typename T>
    static void SetBasicStreams( MeshDesc_t &desc, T &first )
    {
        desc.m_pPosition = first.position;
        desc.m_pColor = reinterpret_cast<unsigned char *>( &first.color );
        desc.m_pTexCoord[0] = first.uv;
        desc.m_VertexSize_Position = desc.m_VertexSize_Color =
            desc.m_VertexSize_TexCoord[0] = desc.m_ActualVertexSize = sizeof( T );
    }

    struct IndexRange { int first, count; unsigned low, high; };
    IndexRange m_ranges[8]{};
    void InvalidateIndices()
    {
        m_gpuIndices.Reset();
        for ( auto &range : m_ranges ) range.count = 0;
    }

    void Submit( int first, int count )
    {
        if ( first == -1 )
        {
            first = 0;
            count = IndexCount();
        }
        if ( first < 0 || count <= 0 || count > IndexCount() - first || !VertexCount() )
            return;
        const auto *indices = m_indexSource->m_indices.Base() + first;
        auto &range = m_indexSource->m_ranges[( unsigned( first ) / 3 ) % 8];
        if ( m_indexSource->IsDynamic() || range.first != first || range.count != count )
        {
            range = { first, count, 65535, 0 };
            for ( int i = 0; i < count; ++i )
            {
                range.low = MIN( range.low, indices[i] );
                range.high = MAX( range.high, indices[i] );
            }
        }
        unsigned low = range.low, high = range.high;
        // A shared index buffer may be submitted with a different vertex stream.
        if ( high >= unsigned( VertexCount() ) ) return;

        // CMeshBuilder already triangulates MATERIAL_QUADS and MATERIAL_POLYGON.
        if ( m_type == MATERIAL_TRIANGLE_STRIP && count >= 3 )
        {
            m_triangles.SetCount( ( count - 2 ) * 3 );
            for ( int i = 0; i < count - 2; ++i )
            {
                m_triangles[3*i] = indices[i + ( i & 1 )];
                m_triangles[3*i + 1] = indices[i + 1 - ( i & 1 )];
                m_triangles[3*i + 2] = indices[i + 2];
            }
            indices = m_triangles.Base();
            count = m_triangles.Count();
        }
        else if ( m_type == MATERIAL_LINES && m_vertexSource == this && m_layout == MeshLayout::UI )
        {
            DrawLines( indices, count );
            return;
        }
        else if ( m_type != MATERIAL_TRIANGLES || count % 3 )
            return;

        IMaterial *material = s_meshMaterial ? s_meshMaterial : m_material;
        auto &source = *m_vertexSource;
        if ( !material )
            return;
        const auto layout = MaterialLayout( material );
        if ( source.m_layout == MeshLayout::World && layout == MeshLayout::UI )
        {
            const bool depthOverride = s_projectorDepthPass && DX11Quality::Pbr() &&
                                       !V_stricmp( material->GetShaderName(), "DepthWrite" );
            m_effects.SetCount( high - low + 1 );
            for ( unsigned i = low; i <= high; ++i )
            {
                const auto &v = source.m_world[i];
                m_effects[i-low] = { { v.position[0], v.position[1], v.position[2] },
                                     { v.uv[0], v.uv[1], v.lightmapUV[0], v.lightmapUV[1] },
                                     DX11::WorldCasterColor( v.color, depthOverride ) };
            }
            m_rebased.SetCount( count );
            for ( int i = 0; i < count; ++i )
                m_rebased[i] = static_cast<unsigned short>( indices[i] - low );
            UISubmit( material, m_effects.Base(), m_effects.Count(), m_rebased.Base(), count );
            return;
        }
        if ( source.m_layout != layout )
            return;
        auto *vb = source.IsDynamic() ? nullptr : &source.m_gpuVertices;
        auto *ib = m_indexSource->IsDynamic() || m_type != MATERIAL_TRIANGLES ? nullptr : &m_indexSource->m_gpuIndices;
        if ( vb && !vb->base )
        {
            switch ( layout )
            {
            case MeshLayout::UI: vb->base = source.m_vertices.Base(); vb->size = VertexCount() * sizeof( DX11::Vertex ); break;
            case MeshLayout::World: vb->base = source.m_world.Base(); vb->size = VertexCount() * sizeof( DX11::WorldVertex ); break;
            case MeshLayout::Model: vb->base = source.m_model.Base(); vb->size = VertexCount() * sizeof( DX11::ModelVertex ); break;
            }
        }
        if ( ib && !ib->base )
        {
            ib->base = m_indexSource->m_indices.Base();
            ib->size = IndexCount() * sizeof( unsigned short );
        }
        if ( layout != MeshLayout::UI ) BindEnvironment( material );
        DX11::MeshScope scope( vb, ib );
        if ( vb || ib )
            low = 0;
        // A material batch usually references a small range of a much larger
        // world vertex buffer. Stream only that range and keep the source
        // indices intact for the other materials in this batch.
        if ( low )
        {
            m_rebased.SetCount( count );
            for ( int i = 0; i < count; ++i )
                m_rebased[i] = static_cast<unsigned short>( indices[i] - low );
            indices = m_rebased.Base();
        }
        const unsigned vertexCount = high - low + 1;
        switch ( source.m_layout )
        {
        case MeshLayout::UI:
            UISubmit( material, source.m_vertices.Base() + low, vertexCount, indices, count );
            break;
        case MeshLayout::World:
            UISubmitWorld( material, !source.IsDynamic(), source.m_world.Base() + low, vertexCount, indices, count );
            break;
        case MeshLayout::Model:
        {
            MeshInstanceData_t colors{};
            colors.m_pColorBuffer = m_colors;
            colors.m_nColorVertexOffsetInBytes = m_colorOffset;
            const auto *previous = s_boundModelColors;
            s_boundModelColors = m_colors && !low ? &colors : nullptr;
            UISubmitModel( material, source.m_model.Base() + low, vertexCount, indices, count );
            s_boundModelColors = previous;
            break;
        }
        }
    }

    void DrawLines( const unsigned short *indices, int count )
    {
        // One-pixel VGUI lines, expanded in panel coordinates. Bound each
        // batch so the generated quad indices always fit in 16 bits.
        while ( count >= 2 )
        {
            const int lines = MIN( count / 2, 16384 );
            m_lineVertices.SetCount( lines * 4 );
            m_triangles.SetCount( lines * 6 );
            for ( int i = 0; i < lines; ++i )
            {
                const auto &a = m_vertices[indices[i*2]];
                const auto &b = m_vertices[indices[i*2 + 1]];
                const float dx = b.position[0] - a.position[0], dy = b.position[1] - a.position[1];
                const float length = sqrtf( dx*dx + dy*dy );
                const float scale = length > 0 ? 0.5f / length : 0.f;
                auto *quad = &m_lineVertices[i*4];
                quad[0] = quad[3] = a;
                quad[1] = quad[2] = b;
                for ( int j = 0; j < 4; ++j )
                {
                    const float side = j < 2 ? scale : -scale;
                    quad[j].position[0] -= side * dy;
                    quad[j].position[1] += side * dx;
                }
                constexpr unsigned short pattern[] = { 0, 1, 2, 0, 2, 3 };
                for ( int j = 0; j < 6; ++j )
                    m_triangles[i*6 + j] = static_cast<unsigned short>( i*4 + pattern[j] );
            }
            UISubmit( m_material, m_lineVertices.Base(), lines * 4, m_triangles.Base(), lines * 6 );
            indices += lines * 2;
            count -= lines * 2;
        }
    }

    IMesh *m_colors = nullptr;
    int m_colorOffset = 0;
    const VertexFormat_t m_lighting;
    CUtlVector<unsigned> m_lightData;
    IMaterial *m_material = nullptr;
    CUIMesh *m_vertexSource = this, *m_indexSource = this;
    MeshLayout m_layout = MeshLayout::UI;
    MaterialPrimitiveType_t m_type = MATERIAL_TRIANGLES;
    int m_vertexCount = 0, m_indexCount = 0, m_modifyCount = 0;
    DX11::StaticStream m_gpuVertices, m_gpuIndices;
    CUtlVector<DX11::Vertex> m_vertices, m_lineVertices, m_effects;
    CUtlVector<RopeControls> m_rope;
    CUtlVector<SpriteControls> m_sprites;
    CUtlVector<DX11::WorldVertex> m_world;
    CUtlVector<DX11::ModelVertex> m_model;
    CUtlVector<StudioInput, CUtlMemoryAligned<StudioInput, 16>> m_studio;
    CUtlVector<unsigned short> m_indices, m_triangles, m_rebased;
};

IMesh *UICreateStaticMesh( VertexFormat_t format, const char *group, IMaterial *material )
{
    // World meshes group by vertex format. The first material in a batch is
    // not necessarily the material bound later for a particular surface.
    MeshLayout layout = MaterialLayout( material );
    if ( group && ( !V_stricmp( group, TEXTURE_GROUP_STATIC_VERTEX_BUFFER_WORLD ) ||
                    !V_stricmp( group, TEXTURE_GROUP_STATIC_VERTEX_BUFFER_DISP ) ) )
        layout = MeshLayout::World;
    else if ( ( group && !V_stricmp( group, TEXTURE_GROUP_STATIC_VERTEX_BUFFER_MODELS ) ) ||
              ( format & VERTEX_BONE_INDEX ) )
        layout = MeshLayout::Model;
    auto *mesh = new CUIMesh( false, group && !V_stricmp( group, TEXTURE_GROUP_STATIC_VERTEX_BUFFER_COLOR )
        ? ( format & VERTEX_NORMAL ? VERTEX_NORMAL : VERTEX_SPECULAR ) : 0 );
    mesh->Bind( material, layout, nullptr, nullptr );
    return mesh;
}

void UIDestroyStaticMesh( IMesh *mesh )
{
    if ( mesh && !static_cast<IVertexBuffer *>( mesh )->IsDynamic() )
        delete mesh;
}

IMesh *UIGetMesh( IMaterial *material, IMesh *vertices = nullptr, IMesh *indices = nullptr )
{
    // BindBatch borrows indices just produced by another dynamic mesh. Keep
    // that stream alive and immutable while rebinding the static vertex source.
    static CUIMesh dynamicMesh, indexedMesh, batchMesh;
    auto &mesh = vertices && indices ? batchMesh : ( vertices || indices ? indexedMesh : dynamicMesh );
    auto *v = dynamic_cast<CUIMesh *>( vertices );
    auto *i = dynamic_cast<CUIMesh *>( indices );
    if ( ( vertices && !v ) || ( indices && !i ) || v == &mesh || i == &mesh )
    {
        static CEmptyMesh empty( true );
        return &empty;
    }
    UIBindMaterial( material );
    MeshLayout layout = MaterialLayout( material );
    // Software-skinned studio paths supply a fixed 48-byte vertex record
    // even for replacement materials, and reuse the static strip's indices.
    if ( !vertices && indices && ( indices->GetVertexFormat() & VERTEX_BONE_INDEX ) )
        layout = MeshLayout::Model;
    mesh.Bind( material, layout, v, i );
    return &mesh;
}
