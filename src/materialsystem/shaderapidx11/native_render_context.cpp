#include "native_render_context.h"
#include <algorithm>
#include <cstring>
#include "tier0/dbg.h"

namespace DX11
{
void SourceRenderContext::Reset()
{
    m_generation++;
    m_invalidated = true;
    m_inPass = false;
    m_pass = {};
    m_mesh = {};
    m_snapshots.clear();
    m_textures.fill( INVALID_SHADERAPI_TEXTURE_HANDLE );
    m_vertexTextures.fill( INVALID_SHADERAPI_TEXTURE_HANDLE );
    for ( auto &value : m_vertexConstants ) value.fill( 0.0f );
    for ( auto &value : m_pixelConstants ) value.fill( 0.0f );
    m_vertexConstantsDirty = m_pixelConstantsDirty = true;
}

void SourceRenderContext::InvalidateAll()
{
    ++m_generation;
    m_invalidated = true;
    m_inPass = false;
    m_pass.snapshot = -1;
    m_pass.passIndex = 0;
    m_pass.passCount = 0;
    m_mesh = {};
    m_vertexConstantsDirty = m_pixelConstantsDirty = true;
}

StateSnapshot_t SourceRenderContext::CreateSnapshot( const SourceSnapshot &snapshot )
{
    if ( m_snapshots.size() >= static_cast<size_t>( std::numeric_limits<StateSnapshot_t>::max() ) )
        return static_cast<StateSnapshot_t>( -1 );
    SourceSnapshot copy = snapshot;
    copy.generation = m_generation;
    m_snapshots.push_back( copy );
    m_invalidated = false;
    return static_cast<StateSnapshot_t>( m_snapshots.size() - 1 );
}

const SourceSnapshot *SourceRenderContext::FindSnapshot( StateSnapshot_t id ) const
{
    if ( id < 0 || static_cast<size_t>( id ) >= m_snapshots.size() )
        return nullptr;
    const SourceSnapshot &snapshot = m_snapshots[id];
    return snapshot.generation == m_generation ? &snapshot : nullptr;
}

void SourceRenderContext::SetSnapshot( StateSnapshot_t id )
{
    if ( !FindSnapshot( id ) )
    {
        m_pass.snapshot = -1;
        m_invalidated = true;
        return;
    }
    m_pass.snapshot = id;
}

void SourceRenderContext::BeginPass( StateSnapshot_t snapshot )
{
    SetSnapshot( snapshot );
    m_inPass = FindSnapshot( snapshot ) != nullptr;
}

void SourceRenderContext::EndPass()
{
    m_inPass = false;
    m_pass.snapshot = -1;
    m_pass.passIndex = 0;
    m_pass.passCount = 0;
    m_mesh = {};
}

void SourceRenderContext::SetRenderTarget( ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth )
{
    m_pass.color = color;
    m_pass.depth = depth;
}

void SourceRenderContext::SetViewport( const ShaderViewport_t &viewport )
{
    m_pass.viewport = viewport;
}

void SourceRenderContext::SetScissorRect( int left, int top, int right, int bottom, bool enable )
{
    m_pass.scissorLeft = left;
    m_pass.scissorTop = top;
    m_pass.scissorRight = right;
    m_pass.scissorBottom = bottom;
    m_pass.scissorEnabled = enable;
}

void SourceRenderContext::UnbindTexture( ShaderAPITextureHandle_t texture )
{
    if ( texture <= 0 ) return;
    std::replace( m_textures.begin(), m_textures.end(), texture, INVALID_SHADERAPI_TEXTURE_HANDLE );
    std::replace( m_vertexTextures.begin(), m_vertexTextures.end(), texture, INVALID_SHADERAPI_TEXTURE_HANDLE );
}

void SourceRenderContext::BindTexture( Sampler_t sampler, ShaderAPITextureHandle_t texture )
{
    if ( sampler < 0 || sampler >= SHADER_SAMPLER_COUNT )
        return;
    m_textures[sampler] = texture;
}

ShaderAPITextureHandle_t SourceRenderContext::BoundTexture( Sampler_t sampler ) const
{
    if ( sampler < 0 || sampler >= SHADER_SAMPLER_COUNT )
        return INVALID_SHADERAPI_TEXTURE_HANDLE;
    return m_textures[sampler];
}

void SourceRenderContext::BindVertexTexture( VertexTextureSampler_t sampler, ShaderAPITextureHandle_t texture )
{
    if ( sampler < 0 || sampler >= static_cast<VertexTextureSampler_t>( m_vertexTextures.size() ) )
        return;
    m_vertexTextures[sampler] = texture;
}

ShaderAPITextureHandle_t SourceRenderContext::BoundVertexTexture( VertexTextureSampler_t sampler ) const
{
    if ( sampler < 0 || sampler >= static_cast<VertexTextureSampler_t>( m_vertexTextures.size() ) )
        return INVALID_SHADERAPI_TEXTURE_HANDLE;
    return m_vertexTextures[sampler];
}

void SourceRenderContext::SetPassIndex( int index, int count )
{
    if ( index < 0 || count <= 0 || index >= count )
    {
        m_pass.passIndex = 0;
        m_pass.passCount = 0;
        return;
    }
    m_pass.passIndex = index;
    m_pass.passCount = count;
}

bool SourceRenderContext::SetVertexConstants( int first, const float *values, int count )
{
    if ( first < 0 || count < 0 || first > MaxConstantRegisters - count || ( count && !values ) )
        return false;
    std::memcpy( m_vertexConstants[first].data(), values, static_cast<size_t>( count ) * 16 );
    m_vertexConstantsDirty = true;
    return true;
}

bool SourceRenderContext::SetPixelConstants( int first, const float *values, int count )
{
    if ( first < 0 || count < 0 || first > MaxConstantRegisters - count || ( count && !values ) )
        return false;
    std::memcpy( m_pixelConstants[first].data(), values, static_cast<size_t>( count ) * 16 );
    m_pixelConstantsDirty = true;
    return true;
}
}
