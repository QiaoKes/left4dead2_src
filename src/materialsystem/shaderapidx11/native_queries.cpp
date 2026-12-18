#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <unordered_map>
#include "native_device.h"
#include "native_device_base.h"
#include "native_perf_detail.h"

namespace DX11
{
namespace
{
struct Occlusion
{
    Microsoft::WRL::ComPtr<ID3D11Query> query;
    enum Status { Idle, Active, Issued } status = Idle;
};
// A query destroyed by device release must not alias another resource even
// when the driver recycles its COM address. Only the backend reads this token.
std::unordered_map<ShaderAPIOcclusionQuery_t, Occlusion> queries;
uintptr_t nextQuery = 0;

void EndActive( Occlusion &item )
{
    if ( item.status == Occlusion::Active && Context() )
    {
        Context()->End( item.query.Get() );
        item.status = Occlusion::Issued;
    }
}
}

void ReleaseQueries()
{
    for ( auto &entry : queries ) EndActive( entry.second );
    queries.clear();
}

ShaderAPIOcclusionQuery_t NativeDeviceBase::CreateOcclusionQueryObject()
{
    if ( IsDeactivated() || !Device() ) return INVALID_SHADERAPI_OCCLUSION_QUERY_HANDLE;
    const D3D11_QUERY_DESC desc{ D3D11_QUERY_OCCLUSION, 0 };
    Occlusion item;
    const HRESULT hr = Device()->CreateQuery( &desc, &item.query );
    if ( FAILED( hr ) )
    {
        Warning( "DX11: occlusion query creation failed (0x%08lX).\n", hr );
        return INVALID_SHADERAPI_OCCLUSION_QUERY_HANDLE;
    }
    ShaderAPIOcclusionQuery_t handle;
    do
    {
        handle = reinterpret_cast<ShaderAPIOcclusionQuery_t>( ++nextQuery );
    } while ( !handle || queries.contains( handle ) );
    queries.emplace( handle, std::move( item ) );
    return handle;
}

void NativeDeviceBase::DestroyOcclusionQueryObject( ShaderAPIOcclusionQuery_t handle )
{
    auto it = queries.find( handle );
    if ( it == queries.end() ) return;
    EndActive( it->second );
    queries.erase( it );
}

void NativeDeviceBase::BeginOcclusionQueryDrawing( ShaderAPIOcclusionQuery_t handle )
{
    if ( IsDeactivated() ) return;
    auto it = queries.find( handle );
    if ( it == queries.end() || it->second.status == Occlusion::Active )
    {
        Warning( "DX11: invalid occlusion query begin.\n" );
        return;
    }
    Context()->Begin( it->second.query.Get() );
    it->second.status = Occlusion::Active;
}

void NativeDeviceBase::EndOcclusionQueryDrawing( ShaderAPIOcclusionQuery_t handle )
{
    if ( IsDeactivated() ) return;
    auto it = queries.find( handle );
    if ( it == queries.end() || it->second.status != Occlusion::Active )
    {
        Warning( "DX11: occlusion query end without begin.\n" );
        return;
    }
    EndActive( it->second );
}

int NativeDeviceBase::OcclusionQuery_GetNumPixelsRendered( ShaderAPIOcclusionQuery_t handle, bool flush )
{
    if ( IsDeactivated() ) return OCCLUSION_QUERY_RESULT_ERROR;
    auto it = queries.find( handle );
    if ( it == queries.end() ) return OCCLUSION_QUERY_RESULT_ERROR;
    if ( it->second.status != Occlusion::Issued ) return OCCLUSION_QUERY_RESULT_PENDING;
    UINT64 pixels = 0;
    const HRESULT hr = Context()->GetData( it->second.query.Get(), &pixels, sizeof( pixels ),
                                            flush ? 0 : D3D11_ASYNC_GETDATA_DONOTFLUSH );
    if ( PerfDetail::enabled.load( std::memory_order_relaxed ) )
    {
        PerfDetail::decisions.queryFlush += flush;
        PerfDetail::decisions.queryPending += hr == S_FALSE;
    }
    if ( hr == S_FALSE ) return OCCLUSION_QUERY_RESULT_PENDING;
    if ( FAILED( hr ) ) return OCCLUSION_QUERY_RESULT_ERROR;
    return pixels > INT32_MAX ? 0 : int( pixels );
}
}
