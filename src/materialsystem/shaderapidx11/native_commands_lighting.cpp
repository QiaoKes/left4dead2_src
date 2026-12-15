// 491f7e1 shaderapidx8.cpp:7301-7833,10015,11562-11743.
#include "native_device_base.h"
#include "../shaderapidx9/hardwareconfig.h"
#include "materialsystem/imesh.h"
#include "materialsystem/ishader.h"
#include "../../common/infectedwoundrenderdata.h"

namespace DX11
{
namespace
{
void UploadLocalVS( NativeDeviceBase &api, const MaterialLightingState_t &state )
{
    const int count = state.m_nLocalLightCount;
    for ( int i = 0; i < count; ++i )
    {
        const auto &light = state.m_pLocalLightDesc[i];
        const bool spot = light.m_Type == MATERIAL_LIGHT_SPOT;
        const float data[][4]{
            { light.m_Color.x, light.m_Color.y, light.m_Color.z, float( light.m_Type == MATERIAL_LIGHT_DIRECTIONAL ) },
            { light.m_Direction.x, light.m_Direction.y, light.m_Direction.z, float( spot ) },
            { light.m_Position.x, light.m_Position.y, light.m_Position.z, 1.f },
            { spot ? light.m_Falloff : 0.f, spot ? light.m_ThetaDot : 1.f, spot ? light.m_PhiDot : 1.f,
              spot ? light.OneOverThetaDotMinusPhiDot() : 1.f },
            { light.m_Attenuation0, light.m_Attenuation1, light.m_Attenuation2, 0.f }
        };
        api.SetVertexShaderConstant( VERTEX_SHADER_LIGHTS + i * 5, data[0], 5 );
    }
    if ( !g_pHardwareConfig->SupportsStaticControlFlow() )
    {
        const float empty[]{ 0,0,0,0, 1,0,0,0, 0,0,0,0, 1,1,1,1, 1,1,1,1 };
        for ( int i = count; i < g_pHardwareConfig->MaxNumLights(); ++i )
            api.SetVertexShaderConstant( VERTEX_SHADER_LIGHTS + i * 5, empty, 5 );
    }
    const int loop[]{ count, 0, 1, 0 };
    api.SetIntegerVertexShaderConstant( 0, loop );
    BOOL enable[VERTEX_SHADER_LIGHT_ENABLE_BOOL_CONST_COUNT];
    for ( int i = 0; i < VERTEX_SHADER_LIGHT_ENABLE_BOOL_CONST_COUNT; ++i ) enable[i] = i < count;
    api.SetBooleanVertexShaderConstant( VERTEX_SHADER_LIGHT_ENABLE_BOOL_CONST, enable, VERTEX_SHADER_LIGHT_ENABLE_BOOL_CONST_COUNT );
    const float countRegister[]{ float( count ), 0, 0, 0 };
    api.SetVertexShaderConstant( 3, countRegister );
}

void UploadLocalPS( NativeDeviceBase &api, int reg, const MaterialLightingState_t &state )
{
    // Light four is packed in the w components of the preceding six registers.
    float values[6][4]{};
    for ( int i = 0; i < state.m_nLocalLightCount; ++i )
    {
        const auto &light = state.m_pLocalLightDesc[i];
        Vector pos;
        if ( light.m_Type == MATERIAL_LIGHT_DIRECTIONAL )
            VectorMA( state.m_vecLightingOrigin, -10000.f, light.m_Direction, pos );
        else pos = light.m_Position;
        for ( int channel = 0; channel < 3; ++channel )
        {
            if ( i == 3 )
            {
                values[channel][3] = light.m_Color[channel];
                values[channel+3][3] = pos[channel];
            }
            else
            {
                values[2*i][channel] = light.m_Color[channel];
                values[2*i+1][channel] = pos[channel];
            }
        }
    }
    api.SetPixelShaderConstant( reg, values[0], 6 );
}

void UploadWounds( NativeDeviceBase &api, const InfectedWoundRenderData_t *wounds, float decal, float aspect )
{
    float scale[]{ 1.f, 1.f, 1.f, 1.f };
    float bias[]{ .5f, .5f, .5f, .5f };
    for ( int i = 0; i < 2; ++i )
    {
        const int reg = VERTEX_SHADER_SHADER_SPECIFIC_CONST_4 + 4 * i;
        if ( !wounds )
        {
            const float farAway[]{ 1000000.f, 0.f, 0.f, 0.f };
            const float unit[]{ 1.f, 1.f, 0.f, 0.f };
            api.SetVertexShaderConstant( reg, farAway );
            api.SetPixelShaderConstant( 7 + i, unit );
            continue;
        }
        const auto &uv = wounds->m_ellipsoidUvScaleBias[i];
        api.SetPixelShaderConstant( 7 + i, uv.Base() );
        bias[i*2] = wounds->m_ellipsoidUvBiasPreClamp[i].x;
        bias[i*2+1] = wounds->m_ellipsoidUvBiasPreClamp[i].y;
        // DX9 intentionally preserved here: both iterations overwrite xy.
        const float width = uv.x * aspect;
        scale[0] = width < uv.y ? 1.f : width / uv.y;
        scale[1] = width < uv.y ? uv.y / width : 1.f;
        const auto &center = wounds->m_ellipsoidCenter[i];
        Vector look = wounds->m_ellipsoidLookAt[i], up = wounds->m_ellipsoidUp[i], side;
        look.NormalizeInPlace();
        up.NormalizeInPlace();
        CrossProduct( look, up, side );
        CrossProduct( side, look, up );
        const auto &axes = wounds->m_ellipsoidScale[i];
        side /= axes.x;
        up /= axes.y;
        look /= axes.z;
        // The original temporary retains the previous side.w for center 1.
        const float clip = wounds->m_bEllipsoid2IsCleanCull ? 0.f : 1.f;
        const float data[][4]{
            { center.x, center.y, center.z, i ? clip : 0.f },
            { look.x, look.y, look.z, decal }, { up.x, up.y, up.z, 0.f }, { side.x, side.y, side.z, clip }
        };
        api.SetVertexShaderConstant( reg, data[0], 2 );
        // Shader-specific slots 10 and 11 wrap to c14-c15, before bone data.
        api.SetVertexShaderConstant( i ? VERTEX_SHADER_SHADER_SPECIFIC_CONST_10 : reg + 2, data[2], 2 );
    }
    api.SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, scale );
    api.SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, bias );
}
}

bool NativeDeviceBase::LightCommand( int op, CommandReader &s, const MeshInstanceData_t &instance )
{
    const auto *lights = instance.m_pLightingState;
    switch ( op )
    {
    case CBICMD_SETVERTEXSHADERLOCALLIGHTING:
    case CBICMD_SETPIXELSHADERLOCALLIGHTING:
    {
        const bool vertex = op == CBICMD_SETVERTEXSHADERLOCALLIGHTING;
        const int reg = vertex ? 0 : s.Read<int>();
        if ( !lights ) return true;
        if ( unsigned( lights->m_nLocalLightCount ) > MATERIAL_MAX_LIGHT_COUNT ) return false;
        if ( vertex ) UploadLocalVS( *this, *lights );
        else UploadLocalPS( *this, reg, *lights );
        break;
    }
    case CBICMD_SETVERTEXSHADERAMBIENTLIGHTCUBE:
    case CBICMD_SETPIXELSHADERAMBIENTLIGHTCUBE:
    {
        const bool vertex = op == CBICMD_SETVERTEXSHADERAMBIENTLIGHTCUBE;
        const int reg = vertex ? VERTEX_SHADER_AMBIENT_LIGHT : s.Read<int>();
        if ( !lights ) return true;
        float cube[6][4];
        for ( int i = 0; i < 6; ++i )
        {
            const auto &v = lights->m_vecAmbientCube[i];
            cube[i][0] = v.x;
            cube[i][1] = v.y;
            cube[i][2] = v.z;
            cube[i][3] = 1.f;
        }
        if ( vertex ) SetVertexShaderConstant( reg, cube[0], 6 );
        else SetPixelShaderConstant( reg, cube[0], 6 );
        break;
    }
    case CBICMD_SETPIXELSHADERAMBIENTLIGHTCUBELUMINANCE:
    case CBICMD_SETPIXELSHADERGLINTDAMPING:
    {
        float value = 0.f;
        if ( lights )
            for ( const auto &v : lights->m_vecAmbientCube ) value += Vector( .3f, .59f, .11f ).Dot( v );
        value = clamp( value / 6.f, 0.f, 1.f );
        if ( op == CBICMD_SETPIXELSHADERGLINTDAMPING )
            value = value > .01f ? 1.f : value * SimpleSplineRemapVal( value, 0.f, .01f, 0.f, 1.f );
        const float data[]{ value, value, value, value };
        SetPixelShaderConstant( s.Read<int>(), data );
        break;
    }
    case CBICMD_SETINFECTEDPIXELSHADERTINTPARAMSANDSHEETOFFSETS:
    {
        const int reg = s.Read<int>();
        const float height = s.Read<float>();
        const auto &src = instance.m_DiffuseModulation;
        const auto packed = uint32( src.z );
        const auto sheet = packed >> 16;
        const float tint[]{ .5f * ( sheet / 2 ), .5f * ( sheet % 2 ), ( src.x + .5f ) / height, ( src.y + .5f ) / height };
        const float amount[]{ 2.f * ( packed & 65535 ) / 65535.f, 0.f, 0.f, 0.f };
        SetPixelShaderConstant( reg, tint );
        SetPixelShaderConstant( 5, amount );
        break;
    }
    case CBICMD_SETINFECTEDVERTEXSHADERWOUNDCONSTANTS:
    {
        const float decal = s.Read<float>();
        UploadWounds( *this, instance.m_pWoundRenderData, decal, s.Read<float>() );
        break;
    }
    default: return false;
    }
    return !RenderContext().PassState().bindingFailed;
}
}
