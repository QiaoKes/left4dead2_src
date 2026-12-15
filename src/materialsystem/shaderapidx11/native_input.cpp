#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <cstring>
#include "native_input.h"
#include "../shaderapidx9/meshbase.h"

namespace DX11
{
using Microsoft::WRL::ComPtr;
namespace
{
DXGI_FORMAT FloatFormat( int n )
{
    static constexpr DXGI_FORMAT formats[]{ DXGI_FORMAT_UNKNOWN, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32G32_FLOAT,
                                           DXGI_FORMAT_R32G32B32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT };
    return unsigned( n ) < 5 ? formats[n] : DXGI_FORMAT_UNKNOWN;
}

bool InputElement( D3D11_INPUT_ELEMENT_DESC &elem, const LayoutKey &key )
{
    const char *name = elem.SemanticName;
    const UINT index = elem.SemanticIndex;
    if ( !_stricmp( name, "COLOR" ) && index && key.colorStride )
    {
        elem.InputSlot = 1;
        elem.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        elem.AlignedByteOffset = 4 * ( index - 1 );
        return elem.AlignedByteOffset + 4 <= key.colorStride;
    }
    const bool flex = index == 1 && ( !_stricmp( name, "POSITION" ) || !_stricmp( name, "NORMAL" ) );
    elem.InputSlot = flex ? 2 : 0;
    const auto format = flex ? key.flex : key.format;
    const UINT stride = flex ? key.flexStride : key.stride;
    if ( flex && !stride )
    {
        // On PC absent flex data has zero weight. A NULL IA slot reads
        // zero, so the same VS signature works with and without deltas.
        elem.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        elem.AlignedByteOffset = 0;
        return true;
    }
    if ( !format || !stride ) return false;
    const bool compressed = CompressionType( format ) == VERTEX_COMPRESSION_ON;
    alignas(32) unsigned char scratch[512]{};
    VertexDesc_t desc{};
    ComputeVertexDesc( scratch, format, desc );
    auto set = [&]( const void *ptr, DXGI_FORMAT type, int size ) {
        if ( !size || !ptr || type == DXGI_FORMAT_UNKNOWN ) return false;
        elem.Format = type;
        elem.AlignedByteOffset = UINT( static_cast<const unsigned char *>( ptr ) - scratch );
        const UINT bytes = type == DXGI_FORMAT_R32G32B32A32_FLOAT ? 16 : type == DXGI_FORMAT_R32G32B32_FLOAT ? 12 :
                           type == DXGI_FORMAT_R32G32_FLOAT ? 8 : 4;
        return elem.AlignedByteOffset <= stride && bytes <= stride - elem.AlignedByteOffset;
    };
    if ( !_stricmp( name, "POSITION" ) && index <= 1 )
        return set( desc.m_pPosition, FloatFormat( format & ( VERTEX_WRINKLE | VERTEX_FORMAT_PAD_POS_NORM ) ? 4 : 3 ),
                    desc.m_VertexSize_Position );
    if ( !_stricmp( name, "NORMAL" ) && index <= 1 )
        return set( desc.m_pNormal, compressed ? DXGI_FORMAT_R8G8B8A8_UINT :
                    FloatFormat( format & VERTEX_FORMAT_PAD_POS_NORM ? 4 : 3 ), desc.m_VertexSize_Normal );
    if ( !_stricmp( name, "BLENDWEIGHT" ) && !index )
        return set( desc.m_pBoneWeight, compressed ? DXGI_FORMAT_R16G16_SINT : DXGI_FORMAT_R32G32_FLOAT,
                    desc.m_VertexSize_BoneWeight );
    if ( !_stricmp( name, "BLENDINDICES" ) && !index )
        return set( desc.m_pBoneMatrixIndex, DXGI_FORMAT_R8G8B8A8_UINT, desc.m_VertexSize_BoneMatrixIndex );
    if ( !_stricmp( name, "COLOR" ) && index <= 1 )
        return index ? set( desc.m_pSpecular, DXGI_FORMAT_B8G8R8A8_UNORM, desc.m_VertexSize_Specular )
                     : set( desc.m_pColor, DXGI_FORMAT_B8G8R8A8_UNORM, desc.m_VertexSize_Color );
    if ( !_stricmp( name, "TEXCOORD" ) && index < VERTEX_MAX_TEXTURE_COORDINATES )
        return set( desc.m_pTexCoord[index], FloatFormat( TexCoordSize( index, format ) ), desc.m_VertexSize_TexCoord[index] );
    if ( !_stricmp( name, "TANGENT" ) && !index )
    {
        if ( UserDataSize( format ) && compressed )
            return set( desc.m_pNormal, DXGI_FORMAT_R8G8B8A8_UINT, desc.m_VertexSize_Normal );
        if ( UserDataSize( format ) )
            return set( desc.m_pUserData, FloatFormat( UserDataSize( format ) ), desc.m_VertexSize_UserData );
        return set( desc.m_pTangentS, FloatFormat( 3 ), desc.m_VertexSize_TangentS );
    }
    if ( !_stricmp( name, "BINORMAL" ) && !index )
        return set( desc.m_pTangentT, FloatFormat( 3 ), desc.m_VertexSize_TangentT );
    return false;
}

}

HRESULT InputLayout( ID3D11Device *device, const SM5Bytecode &code, const LayoutKey &key,
                     ComPtr<ID3D11InputLayout> &result )
{
    result.Reset();
    if ( !device || !code.data || !code.size ) return E_INVALIDARG;
    ComPtr<ID3D11ShaderReflection> reflection;
    HRESULT hr = D3DReflect( code.data, code.size, __uuidof( ID3D11ShaderReflection ),
                              reinterpret_cast<void **>( reflection.GetAddressOf() ) );
    if ( FAILED( hr ) ) return hr;
    D3D11_SHADER_DESC desc{};
    hr = reflection->GetDesc( &desc );
    if ( FAILED( hr ) ) return hr;
    D3D11_INPUT_ELEMENT_DESC elements[D3D11_IA_VERTEX_INPUT_STRUCTURE_ELEMENT_COUNT]{};
    UINT count = 0;
    for ( UINT i = 0; i < desc.InputParameters; ++i )
    {
        D3D11_SIGNATURE_PARAMETER_DESC param{};
        hr = reflection->GetInputParameterDesc( i, &param );
        if ( FAILED( hr ) ) return hr;
        if ( param.SystemValueType != D3D_NAME_UNDEFINED ) continue;
        if ( count == ARRAYSIZE( elements ) ) return E_INVALIDARG;
        auto &element = elements[count];
        element.SemanticName = param.SemanticName;
        element.SemanticIndex = param.SemanticIndex;
        if ( !InputElement( element, key ) )
        {
            if ( !param.ReadWriteMask ) continue;
            Warning( "DX11: vertex format 0x%llx lacks %s%u (strides %u,%u,%u).\n",
                     static_cast<unsigned long long>( key.format ), param.SemanticName, param.SemanticIndex,
                     key.stride, key.colorStride, key.flexStride );
            return DXGI_ERROR_UNSUPPORTED;
        }
        ++count;
    }
    return count ? device->CreateInputLayout( elements, count, code.data, code.size, &result ) : S_OK;
}
}
