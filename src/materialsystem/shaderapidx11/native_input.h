#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <compare>
#include "materialsystem/imaterialsystem.h"
#include "native_sm5.h"

namespace DX11
{
struct LayoutKey
{
    VertexFormat_t format, flex;
    UINT stride, colorStride, flexStride;
    auto operator<=>( const LayoutKey & ) const = default;
};

HRESULT InputLayout( ID3D11Device *device, const SM5Bytecode &code, const LayoutKey &key,
                     Microsoft::WRL::ComPtr<ID3D11InputLayout> &result );
}
