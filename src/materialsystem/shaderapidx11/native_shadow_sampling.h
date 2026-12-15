#pragma once

#include <algorithm>
#include <cmath>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <wrl/client.h>
#include "bitmap/imageformat.h"
#include "native_sm5.h"
#include "native_pipeline.h"

namespace DX11
{
// A Fetch4 declaration is a gather, not a D3D11 comparison sampler.
// Resolve the actual compiled signature once when creating each shader.
inline bool PixelBindings( SM5Bytecode code, UINT &mask, UINT &textures )
{
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    if ( FAILED( D3DReflect( code.data, code.size, IID_PPV_ARGS( &reflection ) ) ) ) return false;
    D3D11_SHADER_DESC desc{};
    if ( FAILED( reflection->GetDesc( &desc ) ) ) return false;
    mask = textures = 0;
    for ( UINT i = 0; i < desc.BoundResources; ++i )
    {
        D3D11_SHADER_INPUT_BIND_DESC binding{};
        if ( FAILED( reflection->GetResourceBindingDesc( i, &binding ) ) ) return false;
        const bool comparison = binding.Type == D3D_SIT_SAMPLER && ( binding.uFlags & D3D_SIF_COMPARISON_SAMPLER );
        if ( comparison || binding.Type == D3D_SIT_TEXTURE )
        {
            if ( binding.BindPoint >= 16 || binding.BindCount > 16 - binding.BindPoint ) return false;
            ( comparison ? mask : textures ) |= ( ( 1u << binding.BindCount ) - 1 ) << binding.BindPoint;
        }
    }
    return true;
}

// D3D9 supplies a normalized offset. One D3D11 integer unit is the
// smallest representable change in the active UNORM depth format.
inline int DepthBiasUnits( float bias, ImageFormat format )
{
    const bool d16 = format == IMAGE_FORMAT_NV_DST16 || format == IMAGE_FORMAT_ATI_DST16;
    return int( std::round( (std::clamp)( bias, -1.f, 1.f ) * ( d16 ? 65535.f : 16777215.f ) ) );
}

inline D3D11_TEXTURE_ADDRESS_MODE SamplerAddress( ShaderTexWrapMode_t mode )
{
    switch ( mode )
    {
    case SHADER_TEXWRAPMODE_REPEAT: return D3D11_TEXTURE_ADDRESS_WRAP;
    case SHADER_TEXWRAPMODE_BORDER: return D3D11_TEXTURE_ADDRESS_BORDER;
    default: return D3D11_TEXTURE_ADDRESS_CLAMP;
    }
}

inline D3D11_SAMPLER_DESC SamplerDesc( const SourceSampler &source, int anisotropy, bool point,
                                       bool shadow, bool mip )
{
    D3D11_SAMPLER_DESC desc{};
    const auto minMode = source.minification;
    desc.AddressU = SamplerAddress( source.wrap[0] );
    desc.AddressV = SamplerAddress( source.wrap[1] );
    desc.AddressW = SamplerAddress( source.wrap[2] );
    desc.ComparisonFunc = shadow ? D3D11_COMPARISON_LESS_EQUAL : D3D11_COMPARISON_NEVER;
    desc.MaxLOD = mip && ( point || minMode >= SHADER_TEXFILTERMODE_NEAREST_MIPMAP_NEAREST ) ? D3D11_FLOAT32_MAX : 0.f;
    desc.MaxAnisotropy = UINT( (std::clamp)( anisotropy, 1, 16 ) );
    const auto reduction = shadow ? D3D11_FILTER_REDUCTION_TYPE_COMPARISON : D3D11_FILTER_REDUCTION_TYPE_STANDARD;
    if ( !point && ( minMode == SHADER_TEXFILTERMODE_ANISOTROPIC ||
                      source.magnification == SHADER_TEXFILTERMODE_ANISOTROPIC ) )
        desc.Filter = D3D11_ENCODE_ANISOTROPIC_FILTER( reduction );
    else
    {
        const bool linearMin = minMode == SHADER_TEXFILTERMODE_LINEAR || minMode == SHADER_TEXFILTERMODE_LINEAR_MIPMAP_NEAREST ||
                               minMode == SHADER_TEXFILTERMODE_LINEAR_MIPMAP_LINEAR;
        const bool linearMip = minMode == SHADER_TEXFILTERMODE_NEAREST_MIPMAP_LINEAR || minMode == SHADER_TEXFILTERMODE_LINEAR_MIPMAP_LINEAR;
        auto filter = [point]( bool linear ) { return linear && !point ? D3D11_FILTER_TYPE_LINEAR : D3D11_FILTER_TYPE_POINT; };
        desc.Filter = D3D11_ENCODE_BASIC_FILTER( filter( linearMin ), filter( source.magnification == SHADER_TEXFILTERMODE_LINEAR ),
                                                filter( linearMip ), reduction );
    }
    return desc;
}
}
