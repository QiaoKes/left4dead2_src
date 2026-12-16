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
    m_failedTargets = 0;
    m_viewportFailed = m_transientFailure = false;
    m_vertexPrograms = {};
    m_pixelPrograms = {};
    m_pipeline = {};
    m_mesh = {};
    m_shadow = {};
    m_vertexIndex = -1;
    m_pixelIndex = 0;
    m_ids.clear();
    m_snapshots.clear();
    m_textures.fill( INVALID_SHADERAPI_TEXTURE_HANDLE );
    m_vertexTextures.fill( INVALID_SHADERAPI_TEXTURE_HANDLE );
    for ( auto &value : m_vertexConstants ) value.fill( 0.0f );
    for ( auto &value : m_pixelConstants ) value.fill( 0.0f );
    m_vertexConstantsDirty = m_pixelConstantsDirty = true;
}

void SourceRenderContext::ResetDynamicState( bool full )
{
    // The texture sampling policy and the snapshot table survive device-state
    // resets. Only a full device teardown can invalidate texture ownership.
    auto textures = std::move( m_pipeline.textures );
    m_pipeline = {};
    m_pipeline.textures = std::move( textures );
    EndPass();
    m_pass.scissorEnabled = false;
    m_vertexIndex = -1;
    m_pixelIndex = 0;
    m_textures.fill( INVALID_SHADERAPI_TEXTURE_HANDLE );
    m_vertexTextures.fill( INVALID_SHADERAPI_TEXTURE_HANDLE );
    if ( full )
    {
        m_vertexConstants = {};
        m_pixelConstants = {};
    }
    m_vertexConstantsDirty = m_pixelConstantsDirty = true;
}

void SourceRenderContext::InvalidateAll()
{
    ++m_generation;
    m_shadow = {};
    m_ids.clear();
    m_snapshots.clear();
    m_invalidated = true;
    m_inPass = false;
    m_transientFailure = false;
    RefreshFailure();
    m_pass.snapshot = -1;
    m_pass.passIndex = 0;
    m_pass.passCount = 0;
    m_mesh = {};
    m_vertexConstantsDirty = m_pixelConstantsDirty = true;
}

// 491f7e1 vertexshaderdx8.cpp:3539-3605 allocates separate handles by
// first request for each (case-insensitive name, static combination).
int SourceRenderContext::Intern( bool vertex, SourceProgram &program )
{
    if ( program.name.empty() ) return -1;
    for ( char &ch : program.name )
        if ( ch >= 'A' && ch <= 'Z' ) ch = char( ch - 'A' + 'a' );
    auto &table = vertex ? m_vertexPrograms : m_pixelPrograms;
    auto [it, inserted] = table.ids.try_emplace( program );
    auto &handle = it->second;
    if ( inserted )
    {
        handle.order = table.serial++;
        handle.id = table.available.empty() ? int( table.ids.size() - 1 ) : table.available.back();
        if ( !table.available.empty() ) table.available.pop_back();
    }
    handle.used = true;
    return handle.id;
}

void SourceRenderContext::ClearProgramReferences()
{
    for ( auto *table : { &m_vertexPrograms, &m_pixelPrograms } )
        for ( auto &entry : table->ids ) entry.second.used = false;
}

void SourceRenderContext::PurgePrograms()
{
    // vertexshaderdx8.cpp:3607-3667 removes in insertion order. CUtlLinkedList
    // puts the most recently released handle at the front of its free list.
    for ( auto *table : { &m_vertexPrograms, &m_pixelPrograms } )
    {
        std::vector<std::pair<uint64_t, int>> released;
        std::erase_if( table->ids, [&]( const auto &entry ) {
            auto handle = entry.second;
            if ( !handle.used ) released.emplace_back( handle.order, handle.id );
            return !handle.used;
        } );
        std::sort( released.begin(), released.end() );
        for ( auto handle : released ) table->available.push_back( handle.second );
    }
}

void SourceRenderContext::SetProgram( bool vertex, const char *name, int index )
{
    auto &program = vertex ? m_shadow.vertexProgram : m_shadow.pixelProgram;
    program = { name ? name : "", index };
    Intern( vertex, program );
}

StateSnapshot_t SourceRenderContext::TakeSnapshot()
{
    // Normalize blend factors only on the stored copy. A later pass can re-enable blending
    // without specifying its factors again (DX9 ComputeAggregateShadowState).
    auto state = m_shadow;
    if ( !state.translucent ) state.colorBlend = { SHADER_BLEND_ONE, SHADER_BLEND_ZERO };
    if ( !state.separateAlpha ) state.alphaBlend = { SHADER_BLEND_ONE, SHADER_BLEND_ZERO };
    if ( !state.alphaTested )
    {
        state.alphaFunc = SHADER_ALPHAFUNC_GEQUAL;
        state.alphaRef = state.translucent && state.colorBlend.src == SHADER_BLEND_SRC_ALPHA &&
                         state.colorBlend.dst == SHADER_BLEND_ONE_MINUS_SRC_ALPHA ? 1 : 0;
    }
    // DX9 clears this flag on the shadow itself, unlike the saved blend factors.
    if ( state.translucent || !state.alphaTested ) state.alphaToCoverage = m_shadow.alphaToCoverage = false;
    return CreateSnapshot( state );
}

StateSnapshot_t SourceRenderContext::CreateSnapshot( const SourceSnapshot &snapshot )
{
    auto key = snapshot;
    const int vertex = Intern( true, key.vertexProgram );
    const int pixel = Intern( false, key.pixelProgram );
    if ( auto it = m_ids.find( key ); it != m_ids.end() ) return it->second;
    if ( m_snapshots.size() > static_cast<size_t>( (std::numeric_limits<StateSnapshot_t>::max)() ) )
        return -1;
    const auto id = static_cast<StateSnapshot_t>( m_snapshots.size() );
    const auto entry = m_ids.emplace( std::move( key ), id ).first;
    m_snapshots.push_back( { &entry->first, vertex, pixel } );
    m_invalidated = false;
    return id;
}

const SourceSnapshot *SourceRenderContext::FindSnapshot( StateSnapshot_t id ) const
{
    if ( id < 0 || static_cast<size_t>( id ) >= m_snapshots.size() ) return nullptr;
    return m_snapshots[id].state;
}

int SourceRenderContext::CompareSnapshots( StateSnapshot_t lhs, StateSnapshot_t rhs ) const
{
    if ( lhs == rhs || !FindSnapshot( lhs ) || !FindSnapshot( rhs ) ) return int( lhs ) - rhs;
    const auto &a = m_snapshots[lhs], &b = m_snapshots[rhs];
    if ( a.vertex != b.vertex ) return a.vertex - b.vertex;
    if ( a.state->vertexProgram.staticIndex != b.state->vertexProgram.staticIndex )
        return a.state->vertexProgram.staticIndex < b.state->vertexProgram.staticIndex ? -1 : 1;
    if ( a.pixel != b.pixel ) return a.pixel - b.pixel;
    if ( a.state->pixelProgram.staticIndex != b.state->pixelProgram.staticIndex )
        return a.state->pixelProgram.staticIndex < b.state->pixelProgram.staticIndex ? -1 : 1;
    return int( lhs ) - rhs;
}

void SourceRenderContext::SetSnapshot( StateSnapshot_t id )
{
    if ( !FindSnapshot( id ) )
    {
        m_pass.snapshot = -1;
        m_invalidated = true;
        m_inPass = false;
        return;
    }
    m_invalidated = false;
    m_pass.snapshot = id;
}

void SourceRenderContext::BeginPass( StateSnapshot_t snapshot )
{
    if ( m_inPass ) m_transientFailure = false; // Previous pass was skipped by Draw(false).
    RefreshFailure();
    m_pass.passIndex = m_pass.passCount = 0;
    SetSnapshot( snapshot );
    m_inPass = FindSnapshot( snapshot ) != nullptr;
}

void SourceRenderContext::EndPass()
{
    m_transientFailure = false;
    RefreshFailure();
    m_inPass = false;
    m_pass.snapshot = -1;
    m_pass.passIndex = 0;
    m_pass.passCount = 0;
}

void SourceRenderContext::SetRenderTarget( ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth )
{
    // Full default-target restoration replaces all slots.
    m_failedTargets = 0;
    RefreshFailure();
    m_pass.color = color;
    m_pass.depth = depth;
}

void SourceRenderContext::MarkTargetFailed( int slot )
{
    // Unaddressable slots can be recovered by a successful slot-zero bind.
    m_failedTargets |= 1u << ( unsigned( slot ) < 8 ? slot : 0 );
    RefreshFailure();
}

void SourceRenderContext::CommitTargetSlot( int slot, ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth )
{
    if ( unsigned( slot ) >= 8 ) return MarkTargetFailed( slot );
    m_failedTargets &= ~( 1u << slot );
    if ( !slot )
    {
        m_pass.color = color;
        m_pass.depth = depth;
    }
    RefreshFailure();
}

void SourceRenderContext::MarkViewportFailed()
{
    m_viewportFailed = true;
    RefreshFailure();
}

void SourceRenderContext::SetViewport( const ShaderViewport_t &viewport )
{
    m_pass.viewport = viewport;
    m_viewportFailed = false;
    RefreshFailure();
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

static void WriteRegisters( std::array<float, 4> *dest, const float *values, int count, bool &dirty )
{
    static_assert( sizeof( *dest ) == 4 * sizeof( float ) );
    const size_t bytes = count * sizeof( *dest );
    // Preserve signed zero and NaN payloads. A pending upload must stay pending.
    if ( !dirty && !std::memcmp( dest, values, bytes ) ) return;
    std::memcpy( dest, values, bytes );
    dirty = true;
}

bool SourceRenderContext::SetVertexConstants( int first, const float *values, int count )
{
    if ( first < 0 || count < 0 || first > MaxConstantRegisters - count || ( count && !values ) )
    {
        MarkBindingFailed();
        return false;
    }
    if ( !count ) return true;
    WriteRegisters( &m_vertexConstants[first], values, count, m_vertexConstantsDirty );
    return true;
}

bool SourceRenderContext::SetPixelConstants( int first, const float *values, int count )
{
    if ( first < 0 || count < 0 || first > MaxConstantRegisters - count || ( count && !values ) )
    {
        MarkBindingFailed();
        return false;
    }
    if ( !count ) return true;
    WriteRegisters( &m_pixelConstants[first], values, count, m_pixelConstantsDirty );
    return true;
}
}
