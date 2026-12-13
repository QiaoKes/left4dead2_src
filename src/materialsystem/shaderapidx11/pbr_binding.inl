// Each pipeline owns its resources and diagnostics for the current device.
#include "BrdfLut.inc"
struct PbrPipeline
{
    ComPtr<ID3D11PixelShader> pbr;
    ComPtr<ID3D11Buffer> pbrConstants;
    ComPtr<ID3D11ShaderResourceView> brdf;
    ComPtr<ID3D11SamplerState> brdfSampler;
    bool pbrFailed = false, iblFailed = false;
    unsigned long long pbrDraws = 0, iblDraws = 0;
    std::set<std::string, std::less<>> drawn, probed, failed;
};

bool Upload( ID3D11DeviceContext *context, ID3D11Buffer *buffer, const void *data, size_t size )
{
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if ( Failed( "Map(constants)", context->Map( buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped ) ) )
        return false;
    std::memcpy( mapped.pData, data, size );
    context->Unmap( buffer, 0 );
    return true;
}

struct PbrConstants
{
    float roughness, metallic;
    unsigned flags;
    float envScale;
};
static_assert( sizeof( PbrConstants ) == 16 );

bool PrepareIbl( ID3D11Device *device, PbrPipeline &pipeline )
{
    if ( pipeline.iblFailed ) return false;
    if ( pipeline.brdfSampler ) return true;
    pipeline.iblFailed = true;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 64;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R16G16_FLOAT;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    const D3D11_SUBRESOURCE_DATA data{ BrdfLut, sizeof( BrdfLut[0] ), 0 };
    ComPtr<ID3D11Texture2D> table;
    if ( Failed( "Create BRDF LUT", device->CreateTexture2D( &desc, &data, &table ) ) ||
         Failed( "Create BRDF view", device->CreateShaderResourceView( table.Get(), nullptr, &pipeline.brdf ) ) )
        return false;
    D3D11_SAMPLER_DESC sampler{};
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxAnisotropy = 1;
    if ( Failed( "Create BRDF sampler", device->CreateSamplerState( &sampler, &pipeline.brdfSampler ) ) ) return false;
    pipeline.iblFailed = false;
    return true;
}

bool BindPbr( ID3D11Device *device, ID3D11DeviceContext *context, const PbrDraw &draw,
              PbrPipeline &pipeline, const void *bytecode, size_t size )
{
    // The two encodings are exclusive, so both reuse the linear slot at t11.
    const auto *parameters = draw.orm ? draw.orm : draw.roughnessMap;
    if ( pipeline.pbrFailed || ( draw.normal && !draw.normal->PrepareLinear() ) ||
         ( parameters && !parameters->PrepareLinear() ) ) return false;
    if ( !pipeline.pbr )
    {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof( PbrConstants );
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if ( Failed( "Create PBR shader", device->CreatePixelShader( bytecode, size, nullptr, &pipeline.pbr ) ) ||
             Failed( "Create PBR buffer", device->CreateBuffer( &desc, nullptr, &pipeline.pbrConstants ) ) )
        {
            pipeline.pbrFailed = true;
            return false;
        }
    }
    const bool ibl = draw.environment && PrepareIbl( device, pipeline );
    const unsigned flags = ( draw.normal ? 1u : 0u ) | ( draw.orm ? 2u : 0u ) | ( ibl ? 4u : 0u ) |
                           ( draw.roughnessMap ? 8u : 0u ) | ( draw.bc5 ? 16u : 0u );
    const PbrConstants values{ draw.roughness, draw.metallic, flags, draw.envScale };
    if ( !Upload( context, pipeline.pbrConstants.Get(), &values, sizeof( values ) ) ) return false;
    context->PSSetConstantBuffers( 2, 1, pipeline.pbrConstants.GetAddressOf() );
    draw.base->Bind( context, 0 );
    if ( draw.normal ) draw.normal->BindLinear( context, 7 );
    if ( parameters ) parameters->BindLinear( context, 11 );
    if ( ibl )
    {
        draw.environment->Bind( context, 12 );
        context->PSSetShaderResources( 13, 1, pipeline.brdf.GetAddressOf() );
        context->PSSetSamplers( 13, 1, pipeline.brdfSampler.GetAddressOf() );
    }
    context->PSSetShader( pipeline.pbr.Get(), nullptr, 0 );
    return true;
}

void ReportPbrDraw( PbrPipeline &pipeline, const PbrDraw &draw, bool bound, const char *kind )
{
    if ( !bound )
    {
        if ( draw.base && pipeline.failed.find( draw.name ) == pipeline.failed.end() )
        {
            pipeline.failed.emplace( draw.name );
            Warning( "DX11_PBR fallback=%s reason=shader_or_texture_binding\n", draw.name );
        }
        return;
    }
    const bool ibl = draw.environment && !pipeline.iblFailed;
    const bool first = pipeline.drawn.find( draw.name ) == pipeline.drawn.end();
    const bool firstProbe = ibl && pipeline.probed.find( draw.name ) == pipeline.probed.end();
    if ( first ) pipeline.drawn.emplace( draw.name );
    if ( firstProbe ) pipeline.probed.emplace( draw.name );
    if ( first || firstProbe )
        Msg( "DX11_PBR draw=%s roughness=%.3f metallic=%.3f normal=%d orm=%d ibl=%d levels=%d scale=%.1f bc5=%d roughness_map=%d kind=%s\n",
             draw.name, draw.roughness, draw.metallic, !!draw.normal, !!draw.orm, ibl,
             ibl ? draw.environment->Levels() : 0, draw.envScale, draw.bc5, !!draw.roughnessMap, kind );
    ++pipeline.pbrDraws;
    if ( ibl ) ++pipeline.iblDraws;
}

void ReportPbrTotals( const PbrPipeline &pipeline, const char *kind )
{
    if ( pipeline.pbrDraws )
        Msg( "DX11_PBR total_draws=%llu ibl_draws=%llu materials=%zu probed=%zu lut_bytes=%u kind=%s\n", pipeline.pbrDraws, pipeline.iblDraws, pipeline.drawn.size(), pipeline.probed.size(), pipeline.brdf ? 64u * 64u * 4u : 0u, kind );
}
