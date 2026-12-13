#pragma once
#include "tier1/utlsymbol.h"
#include "tier1/utlvector.h"
#include "tier1/KeyValues.h"
#include "tier1/strtools.h"
#include "materialsystem/dx11_world_uv.h"

class IMaterial;
class IMaterialInternal;
class ITexture;

namespace PbrPack
{
struct Detail
{
    ITexture *texture;
    float scale, factor;
};

Detail *Apply( IMaterialInternal *material, KeyValues &vmt, CUtlVector<FileNameHandle_t> &includes );
void FinishDetail( IMaterial *material, Detail *&pending );
void Reset();

inline bool Relative( const char *path )
{
    if ( !path || !*path || *path == '/' || strstr( path, ".." ) || strstr( path, "//" ) ) return false;
    for ( const char *p = path; *p; ++p )
    {
        if ( !( *p >= 'a' && *p <= 'z' ) && !( *p >= 'A' && *p <= 'Z' ) &&
             !( *p >= '0' && *p <= '9' ) && !strchr( "_-./", *p ) ) return false;
        if ( *p == '.' && ( p == path || p[-1] == '/' || p[1] == '/' ) ) return false;
    }
    return path[strlen( path )-1] != '/';
}

inline bool AllowsPack( KeyValues &vmt )
{
    // Inspect the author's actual fields, not shader defaults. Even explicit
    // zero or a malformed partial declaration must suppress the whole pack.
    for ( auto *field = vmt.GetFirstSubKey(); field; field = field->GetNextKey() )
    {
        const char *key = field->GetName();
        // ParseMaterialVars tolerates padding, but an exact KeyValues lookup
        // would overlook a padded texture or explicit PBR declaration.
        if ( !*key || strchr( " \t\r\n", *key ) || strchr( " \t\r\n", key[strlen( key ) - 1] ) ) return false;
        if ( !V_strnicmp( key, "$pbr", 4 ) || strchr( key, '?' ) ||
             !V_stricmp( key, "Proxies" ) || !V_stricmp( key, "$fallbackmaterial" ) ) return false;
    }
    return true;
}

// This selected HDR block changes only legacy reflection coefficients. The
// complete VMT is hashed, and all effective texture fields still live at root.
inline bool SameTextureSources( KeyValues &root, KeyValues &selected )
{
    if ( &root == &selected ) return true;
    if ( V_stricmp( root.GetName(), "VertexLitGeneric" ) ||
         V_stricmp( selected.GetName(), "VertexLitGeneric_HDR_dx9" ) ||
         root.FindKey( "VertexLitGeneric_HDR_dx9" ) != &selected ) return false;
    for ( auto *key = selected.GetFirstSubKey(); key; key = key->GetNextKey() )
    {
        const char *name = key->GetName();
        if ( key->GetDataType() == KeyValues::TYPE_NONE ||
             ( V_stricmp( name, "$envmaptint" ) && V_stricmp( name, "$envmapcontrast" ) &&
               V_stricmp( name, "$envmapsaturation" ) ) ) return false;
    }
    return true;
}

// Preserve the v1 digest prefix. Append additional authored texture fields
// in shader declaration order, independent of VMT order and quality defaults.
// textureAt returns nullptr for parameters that aren't textures.
template <typename TextureAt, typename Visit>
bool VisitTextureSources( KeyValues &vmt, int count, TextureAt textureAt, Visit visit )
{
    const char *prefix[] = { "$basetexture", "$bumpmap", "$detail", "$envmapmask", "$selfillummask" };
    auto emit = [&]( const char *key, bool required ) {
        auto *field = vmt.FindKey( key );
        if ( !field ) return !required;
        if ( field->GetDataType() != KeyValues::TYPE_STRING ) return false;
        for ( auto *other = field->GetNextKey(); other; other = other->GetNextKey() )
            if ( !V_stricmp( key, other->GetName() ) ) return false;
        const char *value = field->GetString();
        if ( !*value ) return !required;
        if ( !V_stricmp( key, "$envmap" ) && !V_stricmp( value, "env_cubemap" ) ) return true;
        if ( !visit( value ) ) return false;
        // The same BSP Patch resolves to an HDR cube on an HDR device.
        // Pin both resources so switching HDR cannot silently change the source.
        if ( !V_stricmp( key, "$envmap" ) && vmt.GetInt( "$ssbump" ) &&
             ( !V_strnicmp( value, "maps/", 5 ) || !V_strnicmp( value, "maps\\", 5 ) ) )
        {
            char hdr[MAX_PATH];
            if ( V_strlen( value ) + 5 > sizeof( hdr ) ) return false;
            V_snprintf( hdr, sizeof( hdr ), "%s.hdr", value );
            return visit( hdr );
        }
        return true;
    };
    for ( const auto *key : prefix )
        if ( !emit( key, key == prefix[0] ) ) return false;
    for ( int i = 0; i < count; ++i )
    {
        const char *key = textureAt( i );
        if ( !key ) continue;
        bool inPrefix = false;
        for ( const auto *original : prefix )
            if ( !V_stricmp( key, original ) ) inPrefix = true;
        if ( !inPrefix && !emit( key, false ) ) return false;
    }
    return true;
}

struct Inputs
{
    bool originalAlbedo = false;
    const char *albedo = nullptr, *normal = nullptr, *roughnessMap = nullptr, *orm = nullptr;
    const char *detail = nullptr, *probe = nullptr;
    float roughness = .5f, metallic = 0.f, scale = 1.f, factor = 1.f;
};

inline bool ReadInputs( KeyValues &entry, bool world, Inputs &out )
{
    Inputs result;
    unsigned seen = 0;
    const char *fields[] = { "source_digest", "albedo", "normal", "roughness", "orm",
                            "metallic", "detail", "detail_scale", "detail_factor", "probe", "original_albedo" };
    constexpr unsigned fieldCount = sizeof( fields ) / sizeof( fields[0] );
    for ( auto *key = entry.GetFirstSubKey(); key; key = key->GetNextKey() )
    {
        unsigned i = 0;
        while ( i < fieldCount && V_stricmp( fields[i], key->GetName() ) ) ++i;
        if ( i == fieldCount || ( seen & ( 1u << i ) ) || key->GetDataType() == KeyValues::TYPE_NONE ) return false;
        seen |= 1u << i;
    }
    // A manifest entry is selected by the digest before channel binding. Keep
    // malformed values from being accepted as a future digest if the caller
    // reuses this parser independently of Apply().
    if ( auto *digest = entry.FindKey( "source_digest" ) )
    {
        const char *value = digest->GetString();
        if ( digest->GetDataType() != KeyValues::TYPE_STRING ||
             V_strlen( value ) != 14 || V_strncmp( value, "crc32:", 6 ) ) return false;
        for ( int i = 6; i < 14; ++i )
            if ( !( ( value[i] >= '0' && value[i] <= '9' ) ||
                    ( value[i] >= 'a' && value[i] <= 'f' ) ||
                    ( value[i] >= 'A' && value[i] <= 'F' ) ) ) return false;
    }
    auto scalar = [&entry]( const char *key, float &value ) {
        auto *field = entry.FindKey( key );
        if ( !field ) return true;
        if ( field->GetDataType() != KeyValues::TYPE_INT && field->GetDataType() != KeyValues::TYPE_FLOAT ) return false;
        value = field->GetFloat();
        return true;
    };
    auto image = [&entry]( const char *key, const char *&value ) {
        if ( !entry.FindKey( key ) ) return true;
        value = entry.GetString( key );
        return Relative( value ) && !V_stricmp( V_GetFileExtension( value ) ? V_GetFileExtension( value ) : "", "dds" );
    };
    if ( auto *original = entry.FindKey( "original_albedo" ) )
    {
        if ( original->GetDataType() != KeyValues::TYPE_INT || original->GetInt() != 1 ||
             entry.FindKey( "albedo" ) || !entry.FindKey( "source_digest" ) ||
             !( entry.FindKey( "normal" ) || entry.FindKey( "roughness" ) || entry.FindKey( "metallic" ) ||
                entry.FindKey( "orm" ) || entry.FindKey( "detail" ) ) ) return false;
        result.originalAlbedo = true;
    }
    if ( !image( "albedo", result.albedo ) || !( result.albedo || result.originalAlbedo ) || !image( "normal", result.normal ) ||
         !image( "orm", result.orm ) || !image( "detail", result.detail ) ) return false;
    if ( result.orm && entry.FindKey( "roughness" ) ) return false;
    if ( entry.GetDataType( "roughness" ) == KeyValues::TYPE_STRING )
    {
        if ( !image( "roughness", result.roughnessMap ) ) return false;
    }
    else if ( !scalar( "roughness", result.roughness ) ) return false;
    if ( !scalar( "metallic", result.metallic ) || !( result.metallic >= 0 && result.metallic <= 1 ) ||
         !( result.roughness >= 0 && result.roughness <= 1 ) ) return false;
    if ( !result.detail && ( entry.FindKey( "detail_scale" ) || entry.FindKey( "detail_factor" ) ) ) return false;
    if ( result.detail && ( !world || !scalar( "detail_scale", result.scale ) || !scalar( "detail_factor", result.factor ) ||
         !DX11::IsWorldDetail( 0, false, false, result.scale, result.factor ) ) ) return false;
    if ( entry.FindKey( "probe" ) )
    {
        result.probe = entry.GetString( "probe" );
        if ( !world || !Relative( result.probe ) || V_GetFileExtension( result.probe ) ||
             !V_stricmp( result.probe, "env_cubemap" ) ) return false;
    }
    out = result;
    return true;
}
}
