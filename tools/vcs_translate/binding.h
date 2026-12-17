#pragma once

#include "mojoshader.h"
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>

namespace vcs_translate
{
// MojoShader's pinned HLSL profile keeps the D3D9 register number in each
// alias and ARRAYBASE name, even when it packs noncontiguous uniforms.
// The native renderer uploads the entire register files (native_commands.h,
// native_render_context.h). Do not remap DEF/DEFI/DEFB literals.
inline std::string adapt_bindings( const MOJOSHADER_parseData &data )
{
    const bool vs = data.shader_type == MOJOSHADER_TYPE_VERTEX;
    if ( ( !vs && data.shader_type != MOJOSHADER_TYPE_PIXEL ) ||
         data.major_ver < 2 || data.major_ver > 3 || data.error_count ||
         !data.output || data.output_len <= 0 )
        throw std::runtime_error( "Expected parsed SM2/3 vertex or pixel shader" );

    std::string hlsl( data.output, data.output_len );
    // Source's DX9 D3DCOLOR bone indices arrive normalized and BGR-swizzled.
    // native_input.cpp binds the same four bytes as R8G8B8A8_UINT.
    if ( vs && hlsl.find( ": BLENDINDICES0;" ) != std::string::npos )
    {
        static const std::regex indices( R"(float4 m_(v[0-9]+) : BLENDINDICES0;)" );
        std::smatch field;
        if ( !std::regex_search( hlsl, field, indices ) )
            throw std::runtime_error( "Unrecognized bone indices" );
        const auto name = field[1].str();
        const auto alias = "#define " + name + " input.m_" + name;
        const auto pos = hlsl.find( alias );
        if ( pos == std::string::npos )
            throw std::runtime_error( "Unrecognized bone index alias" );
        const auto offset = field.position();
        hlsl.replace( pos, alias.size(), "#define " + name + " (float4(input.m_" + name + ".zyxw) / 255.0)" );
        hlsl.replace( offset, 6, "uint4" );
    }
    // D3D9 VPOS is integer-centered. D3D11 SV_Position is pixel-centered.
    if ( !vs && hlsl.find( "m_vPos : SV_Position;" ) != std::string::npos )
    {
        constexpr char alias[] = "#define vPos input.m_vPos";
        const auto pos = hlsl.find( alias );
        if ( pos == std::string::npos )
            throw std::runtime_error( "Unrecognized VPOS binding" );
        hlsl.replace( pos, sizeof( alias ) - 1,
                      "#define vPos (input.m_vPos - float4(0.5, 0.5, 0, 0))" );
    }
    // MojoShader emits explicit slots already. Check both the slot and the
    // resource dimension. Comparison state and actual SRVs require draw data.
    for ( int i = 0; i < data.sampler_count; ++i )
    {
        const auto &s = data.samplers[i];
        if ( s.index < 0 || s.index >= ( vs ? 4 : 16 ) || s.texbem )
            throw std::runtime_error( "Unsupported sampler slot or TEXBEM" );
        const char *type;
        switch ( s.type )
        {
            case MOJOSHADER_SAMPLER_2D: type = "Texture2D"; break;
            case MOJOSHADER_SAMPLER_CUBE: type = "TextureCube"; break;
            case MOJOSHADER_SAMPLER_VOLUME: type = "Texture3D"; break;
            default: throw std::runtime_error( "Unknown texture dimension" );
        }
        const auto n = std::to_string( s.index );
        if ( hlsl.find( type + ( " s" + n + "_texture : register(t" + n + ");" ) ) == std::string::npos ||
             hlsl.find( "SamplerState s" + n + " : register(s" + n + ");" ) == std::string::npos )
            throw std::runtime_error( "Mismatched texture/sampler at s" + n );
    }

    for ( int i = 0; i < data.uniform_count; ++i )
    {
        const auto &u = data.uniforms[i];
        const int limit = u.type == MOJOSHADER_UNIFORM_FLOAT ? 256 : 16;
        if ( u.index < 0 || u.index >= limit || u.array_count < 0 || u.array_count > limit - u.index )
            throw std::runtime_error( "Uniform exceeds native register file" );
    }
    const auto start = hlsl.find( "cbuffer main_Uniforms : register(b0)" );
    if ( start == std::string::npos )
    {
        if ( hlsl.find( "uniforms_" ) != std::string::npos || hlsl.find( "cbuffer" ) != std::string::npos )
            throw std::runtime_error( "Unknown uniform buffer layout" );
        return hlsl;
    }
    const auto end = hlsl.find( "};", start );
    if ( end == std::string::npos )
        throw std::runtime_error( "Incomplete uniform buffer" );
    hlsl.replace( start, end + 2 - start,
        "cbuffer SourceConstants : register(b0) { float4 c[256]; };\n"
        "cbuffer SourceIntegerConstants : register(b1) { int4 ireg[16]; int4 packedB[4]; };" );

    static const std::regex alias( R"(\s*#define ([cib])([0-9]{1,3}) uniforms_(float4|int4|bool)\[[0-9]+\]\s*)" );
    static const std::regex base( R"(\s*const int ARRAYBASE_([0-9]{1,3}) = [0-9]+;\s*)" );
    static const std::regex relative( R"(uniforms_float4\[(?=\(?ARRAYBASE_[0-9]+ \+ ))" );
    std::istringstream input( hlsl );
    std::string output, line;
    std::smatch match;
    while ( std::getline( input, line ) )
    {
        if ( line.ends_with( '\r' ) ) line.pop_back();
        if ( line.find( "const int ARRAYBASE_" ) != std::string::npos )
        {
            if ( !std::regex_match( line, match, base ) || std::stoi( match[1] ) >= 256 )
                throw std::runtime_error( "Unrecognized relative register base" );
            line = "\tconst int ARRAYBASE_" + match[1].str() + " = " + match[1].str() + ";";
        }
        else if ( line.find( "uniforms_" ) != std::string::npos )
        {
            if ( std::regex_match( line, match, alias ) )
            {
                const auto index = match[2].str();
                const int n = std::stoi( index );
                const auto prefix = "\t#define " + match[1].str() + index + " ";
                if ( match[1] == "c" && match[3] == "float4" && n < 256 )
                    line = prefix + "c[" + index + "]";
                else if ( match[1] == "i" && match[3] == "int4" && n < 16 )
                    line = prefix + "ireg[" + index + "]";
                else if ( match[1] == "b" && match[3] == "bool" && n < 16 )
                    line = prefix + "(packedB[" + std::to_string( n / 4 ) + "]." + "xyzw"[n % 4] + " != 0)";
                else
                    throw std::runtime_error( "Invalid uniform alias " + line );
            }
            else
                line = std::regex_replace( line, relative, "c[" );
            if ( line.find( "uniforms_" ) != std::string::npos )
                throw std::runtime_error( "Unsupported packed uniform access " + line );
        }
        output += line + '\n';
    }
    return output;
}
}
