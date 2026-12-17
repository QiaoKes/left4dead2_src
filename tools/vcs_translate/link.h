#pragma once

#include <map>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace vcs_translate
{
// Accept only structures emitted by the pinned MojoShader profile. DX11
// consumes registers in signature order, including unused VS output slots.
inline std::string link_inputs( const std::string &vs, const std::string &ps )
{
    struct Field { std::string type, name, semantic; };
    struct Signature
    {
        size_t begin, end;
        std::vector<Field> fields;
        std::map<std::string, size_t> slots;
    };
    auto signature = []( const std::string &source, const std::string &name )
    {
        static const std::regex member( R"(\s*(float[234]?|bool) (\w+) : (\w+);\s*)" );
        const auto position = source.find( "struct " + name );
        const auto open = source.find( '{', position );
        const auto close = source.find( "};", open );
        if ( close == std::string::npos )
            throw std::runtime_error( "Missing or incomplete " + name );
        Signature result{open + 1, close, {}, {}};
        std::istringstream body( source.substr( result.begin, close - result.begin ) );
        std::string line;
        while ( std::getline( body, line ) )
        {
            const auto first = line.find_first_not_of( " \t\r" );
            if ( first == std::string::npos || line.compare( first, 2, "//" ) == 0 ) continue;
            std::smatch match;
            if ( !std::regex_match( line, match, member ) )
                throw std::runtime_error( "Unknown signature field " + line );
            if ( !result.slots.emplace( match[3].str(), result.fields.size() ).second )
                throw std::runtime_error( "Duplicate semantic " + match[3].str() );
            result.fields.push_back( {match[1], match[2], match[3]} );
        }
        return result;
    };
    const auto outputs = signature( vs, "main_Output" );
    if ( !outputs.slots.contains( "SV_Position" ) )
        throw std::runtime_error( "Missing vertex SV_Position" );
    if ( ps.find( "struct main_Input" ) == std::string::npos && ps.find( " main()" ) != std::string::npos )
        return ps;
    const auto inputs = signature( ps, "main_Input" );
    std::string body = "\n";
    for ( const auto &out : outputs.fields )
    {
        std::string name = "unused_" + out.name;
        if ( auto it = inputs.slots.find( out.semantic ); it != inputs.slots.end() )
        {
            const auto &in = inputs.fields[it->second];
            if ( in.type != out.type )
                throw std::runtime_error( "Signature type mismatch for " + in.semantic );
            name = in.name;
        }
        body += "\t" + out.type + " " + name + " : " + out.semantic + ";\n";
    }
    for ( const auto &in : inputs.fields )
    {
        if ( outputs.slots.contains( in.semantic ) ) continue;
        if ( in.semantic != "SV_IsFrontFace" || in.type != "bool" )
            throw std::runtime_error( "Missing vertex output " + in.semantic );
        body += "\tbool " + in.name + " : SV_IsFrontFace;\n";
    }
    return ps.substr( 0, inputs.begin ) + body + ps.substr( inputs.end );
}
}
