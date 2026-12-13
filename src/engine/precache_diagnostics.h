#pragma once

#include <cstring>
#include <string_view>
#include "../public/soundchars.h"

namespace PrecacheTrace
{
// Do not turn inline models, sentences, voice streams or malformed table
// entries into extra filesystem requests. Keep the original name in the log.
inline bool LookupPath( const char *name, bool sound, char *out, size_t capacity )
{
    if ( !name )
        return false;
    if ( sound )
    {
        if ( TestSoundChar( name, CHAR_SENTENCE ) || TestSoundChar( name, CHAR_USERVOX ) )
            return false;
        name = PSkipSoundChars( name );
    }
    const std::string_view file( name );
    const std::string_view prefix = sound ? "sound/" : "";
    if ( file.empty() || file.size() + prefix.size() >= capacity ||
         file.find_first_of( ":*?\"<>|\r\n\t" ) != file.npos )
        return false;
    for ( auto rest = file; ; )
    {
        const auto separator = rest.find_first_of( "/\\" );
        const auto part = rest.substr( 0, separator );
        if ( part.empty() || part == "." || part == ".." )
            return false;
        if ( separator == rest.npos )
            break;
        rest.remove_prefix( separator + 1 );
    }
    std::memcpy( out, prefix.data(), prefix.size() );
    for ( size_t i = 0; i < file.size(); ++i )
        out[prefix.size() + i] = file[i] == '\\' ? '/' : file[i];
    out[prefix.size() + file.size()] = '\0';
    return true;
}

// Compare only the physical source preceding the entire normalized logical path.
inline const char *ResolvedSource( std::string_view resolved, std::string_view logical )
{
    if ( logical.empty() || resolved.size() <= logical.size() + 1 )
        return "unknown";
    const auto split = resolved.size() - logical.size() - 1;
    if ( resolved[split] != '/' || _strnicmp( resolved.data() + split + 1, logical.data(), logical.size() ) )
        return "unknown";
    if ( split >= 4 )
    {
        const char *ext = resolved.data() + split - 4;
        if ( !_strnicmp( ext, ".vpk", 4 ) ) return "vpk";
        if ( !_strnicmp( ext, ".bsp", 4 ) ) return "bsp";
        if ( !_strnicmp( ext, ".zip", 4 ) ) return "pack";
    }
    return "loose";
}
}

// One table during one level. Never retain table or resource pointers.
struct PrecacheUsage
{
    int peak = 0;
    int capacity = 0;
    bool warned = false;
    bool failed = false;

    bool Observe( int count, int limit )
    {
        if ( limit <= 0 || count < 0 )
            return false;
        capacity = limit;
        if ( count > peak )
            peak = count;
        if ( warned || count < limit - limit / 10 )
            return false;
        warned = true;
        return true;
    }

    bool FirstFailure()
    {
        if ( failed )
            return false;
        failed = true;
        return true;
    }
};

class INetworkStringTable;
struct PrecacheDiagnostics
{
    PrecacheUsage models, sounds;
    void Record( PrecacheUsage &usage, const char *side, const char *map, INetworkStringTable *table,
                 const char *resource, const char *failure = nullptr );
    void Finish( const char *side, const char *map );
};

extern PrecacheDiagnostics g_ServerPrecacheDiagnostics;
