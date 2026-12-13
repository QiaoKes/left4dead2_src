#include "pch_materialsystem.h"
#include "pbr_pack.h"
#include "pbr_dds.h"
#include "itextureinternal.h"
#include "materialsystem/dx11_quality.h"
#include "materialsystem/ishader.h"
#include "tier1/checksum_crc.h"
#include "tier1/utldict.h"
#include "tier1/KeyValues.h"
#include "tier1/utlbuffer.h"
#include "tier0/memdbgon.h"

namespace PbrPack
{
// KeyValues paths containing '/' are literal material names, not FindKey paths.
// Only the manifest is cached. Re-resolve the winning files on every material load.
struct Pack
{
    char root[MAX_PATH]{};
    KeyValues *manifest = nullptr;
    CUtlDict<KeyValues *, int> entries;

    void Load( const char *base, const char *folder )
    {
        if ( V_strlen( base ) + V_strlen( folder ) + 16 >= MAX_PATH ) return;
        V_snprintf( root, sizeof( root ), "%s/%s", base, folder );
        char file[MAX_PATH];
        V_snprintf( file, sizeof( file ), "%s/materials.kv", root );
        CUtlBuffer data( 0, 0, CUtlBuffer::TEXT_BUFFER );
        if ( !g_pFullFileSystem->ReadFile( file, nullptr, data, 8 * 1024 * 1024 + 1 ) ||
             !data.TellPut() || data.TellPut() > 8 * 1024 * 1024 ) return;
        data.PutChar( 0 );
        const char *text = (const char *)data.Base();
        if ( strchr( text, '#' ) || int( strlen( text ) ) != data.TellPut() - 1 ) return;
        manifest = new KeyValues( "Materials" );
        if ( !manifest->LoadFromBuffer( file, text ) || V_stricmp( manifest->GetName(), "Materials" ) ||
             V_strcmp( manifest->GetString( "version" ), "1" ) || manifest->GetNextKey() ) return;
        for ( auto *entry = manifest->GetFirstTrueSubKey(); entry; entry = entry->GetNextTrueSubKey() )
        {
            int i = entries.Find( entry->GetName() );
            if ( i == entries.InvalidIndex() ) entries.Insert( entry->GetName(), entry );
            else entries[i] = nullptr; // ambiguous material
        }
    }
};

static Pack packs[2];
static bool initialized;

void Reset()
{
    for ( auto &pack : packs )
    {
        pack.entries.Purge();
        if ( pack.manifest ) pack.manifest->deleteThis();
        pack.manifest = nullptr;
    }
    initialized = false;
}

static void Load()
{
    initialized = true;
    char base[MAX_PATH];
    const DWORD n = GetModuleFileNameA( nullptr, base, sizeof( base ) );
    if ( !n || n >= sizeof( base ) ) return;
    V_StripFilename( base );
    if ( strlen( base ) + 16 >= sizeof( base ) ) return;
    V_strcat_safe( base, "/enhanced/packs" );
    const char *overrideRoot = CommandLine()->ParmValue( "-pbrpackroot", "" );
    if ( *overrideRoot && V_IsAbsolutePath( overrideRoot ) && strlen( overrideRoot ) < sizeof( base ) )
        V_strcpy_safe( base, overrideRoot );
    packs[0].Load( base, "local" );
    packs[1].Load( base, "base" );
}

static bool HashFile( CRC32_t &total, const char *logical )
{
    char path[MAX_PATH];
    if ( strlen( logical ) >= sizeof( path ) ) return false;
    V_strcpy_safe( path, logical );
    V_FixSlashes( path, '/' );
    V_strlower( path );
    if ( !Relative( path ) ) return false;
    char *resolved = nullptr;
    FileHandle_t file = g_pFullFileSystem->OpenEx( path, "rb", 0, "GAME", &resolved );
    if ( !file ) return false;
    unsigned remaining = g_pFullFileSystem->Size( file );
    CRC32_t content;
    CRC32_Init( &content );
    bool ok = remaining && resolved && *resolved;
    while ( ok && remaining )
    {
        char bytes[16384];
        int count = remaining > sizeof( bytes ) ? sizeof( bytes ) : remaining;
        ok = g_pFullFileSystem->Read( bytes, count, file ) == count;
        if ( ok ) CRC32_ProcessBuffer( &content, bytes, count );
        remaining -= count;
    }
    CRC32_Final( &content );
    g_pFullFileSystem->Close( file );
    if ( ok )
    {
        V_FixSlashes( resolved, '/' );
        V_strlower( resolved );
        int split = int( strlen( resolved ) ) - int( strlen( path ) ) - 1;
        ok = split > 0 && resolved[split] == '/' && !strcmp( resolved + split + 1, path );
        if ( ok )
        {
            resolved[split] = 0;
            // Built-in archives use <content directory>/<store>. Keep addon
            // subdirectories so a workshop copy differs from a manual install.
            const char *source = strstr( resolved, "/addons/" );
            if ( source ) ++source;
            else
            {
                source = strrchr( resolved, '/' );
                if ( !source ) source = resolved;
                else
                {
                    ++source;
                    if ( V_stristr( source, ".vpk" ) || V_stristr( source, ".bsp" ) )
                    {
                        --source;
                        while ( source > resolved && source[-1] != '/' ) --source;
                    }
                }
            }
            char record[MAX_PATH * 3 + 20];
            V_snprintf( record, sizeof( record ), "%s\n%s\n%08lx\n", path, source, content );
            CRC32_ProcessBuffer( &total, record, V_strlen( record ) );
            if ( CommandLine()->FindParm( "-tracevpk" ) )
                Msg( "PBR_SOURCE path=%s source=%s crc=%08lx\n", path, source, content );
        }
    }
    free( resolved );
    return ok;
}

static bool Digest( const char *name, const IShader &shader, KeyValues &vmt,
                    CUtlVector<FileNameHandle_t> &includes, char (&out)[16] )
{
    CRC32_t crc;
    CRC32_Init( &crc );
    char path[MAX_PATH];
    if ( strlen( name ) + 15 >= sizeof( path ) ) return false;
    V_snprintf( path, sizeof( path ), "materials/%s.vmt", name );
    if ( !HashFile( crc, path ) ) return false;
    for ( int i = 0; i < includes.Count(); ++i )
        if ( !g_pFullFileSystem->String( includes[i], path, sizeof( path ) ) || !HashFile( crc, path ) ) return false;
    auto textureAt = [&shader]( int i ) -> const char * {
        const auto &param = shader.GetParamInfo( i );
        return param.m_Type == SHADER_PARAM_TYPE_TEXTURE ? param.m_pName : nullptr;
    };
    auto hashTexture = [&]( const char *value ) {
        if ( strlen( value ) + 15 >= sizeof( path ) ) return false;
        char logical[MAX_PATH];
        NormalizeTextureName( value, logical, sizeof( logical ) );
        if ( !Relative( logical ) ) return false;
        V_snprintf( path, sizeof( path ), "materials/%s.vtf", logical );
        includes.AddToTail( g_pFullFileSystem->FindOrAddFileName( path ) );
        return HashFile( crc, path );
    };
    if ( !VisitTextureSources( vmt, shader.GetParamCount(), textureAt, hashTexture ) ) return false;
    CRC32_Final( &crc );
    V_snprintf( out, sizeof( out ), "crc32:%08lx", crc );
    return true;
}
static IMaterialVar *Var( IMaterial *material, const char *name )
{
    bool found = false;
    IMaterialVar *var = material->FindVar( name, &found, false );
    return found ? var : nullptr;
}

static bool Bind( IMaterial *material, const Pack &pack, const Inputs &input, Detail *&pending )
{
    using PbrDds::Channel;
    struct Slot
    {
        const char *path, *parameter;
        Channel channel;
        IMaterialVar *var = nullptr;
        ITexture *texture = nullptr;
    };
    Slot slots[] = {
        { input.albedo, "$pbrbasecolor", Channel::Albedo },
        { input.normal, "$pbrnormal", Channel::Normal },
        { input.orm, "$pbrorm", Channel::Orm },
        { input.roughnessMap, "$pbrroughnessmap", Channel::Roughness },
        { input.detail, "$detail", Channel::Detail }
    };
    auto *version = Var( material, "$pbrversion" );
    auto *roughness = Var( material, "$pbrroughness" );
    auto *metallic = Var( material, "$pbrmetallic" );
    auto *probe = Var( material, "$pbrprobe" );
    auto *original = input.originalAlbedo ? Var( material, "$dx11originalalbedo" ) : nullptr;
    if ( input.originalAlbedo && !original ) return false;
    if ( !version || !roughness || !metallic || ( input.probe && !probe ) ) return false;
    for ( auto &slot : slots )
    {
        if ( !slot.path ) continue;
        slot.var = Var( material, slot.parameter );
        if ( !slot.var || strlen( pack.root ) + strlen( slot.path ) + 2 > MAX_PATH ) return false;
        char file[MAX_PATH];
        V_snprintf( file, sizeof( file ), "%s/%s", pack.root, slot.path );
        // Do not follow a directory junction or symlink out of the selected pack.
        for ( char *p = file + strlen( pack.root ); ; ++p )
        {
            if ( *p && *p != '/' ) continue;
            char sep = *p;
            *p = 0;
            const DWORD attributes = GetFileAttributesA( file );
            *p = sep;
            if ( attributes == INVALID_FILE_ATTRIBUTES || ( attributes & FILE_ATTRIBUTE_REPARSE_POINT ) ) return false;
            if ( !sep ) break;
        }
        slot.texture = FindOrLoadPbrDds( file, slot.channel );
        if ( !slot.texture || slot.texture->IsError() ) return false;
    }

    // Only commit after every supplied channel has passed. Keep the legacy detail
    // intact until SHADER_INIT confirms this surface can actually use PBR.
    for ( auto &slot : slots )
    {
        if ( !slot.texture ) continue;
        if ( slot.channel == Channel::Detail )
        {
            slot.texture->IncrementReferenceCount();
            pending = new Detail{ slot.texture, input.scale, input.factor };
        }
        else slot.var->SetTextureValue( slot.texture );
    }
    if ( original ) original->SetIntValue( 1 );
    if ( input.probe ) probe->SetStringValue( input.probe );
    roughness->SetFloatValue( input.roughness );
    metallic->SetFloatValue( input.metallic );
    version->SetIntValue( 1 );
    return true;
}

Detail *Apply( IMaterialInternal *material, KeyValues &vmt, CUtlVector<FileNameHandle_t> &includes )
{
    if ( !DX11Quality::Pbr() || !GetModuleHandleA( "shaderapidx11.dll" ) ) return nullptr;
    const bool world = !V_stricmp( vmt.GetName(), "LightmappedGeneric" );
    if ( !world && V_stricmp( vmt.GetName(), "VertexLitGeneric" ) ) return nullptr;
    if ( !initialized ) Load();
    const char *name = material->GetName();
    char digest[16]{};
    for ( auto &pack : packs )
    {
        int index = pack.entries.Find( name );
        if ( index == pack.entries.InvalidIndex() ) continue;
        if ( !AllowsPack( vmt ) ) return nullptr;
        if ( !*digest )
        {
            const IShader *shader = material->GetShader();
            if ( !shader || !Digest( name, *shader, vmt, includes, digest ) )
            {
                Warning( "PBR_PACK material=%s reason=unresolved_source\n", name );
                return nullptr;
            }
            if ( CommandLine()->FindParm( "-tracevpk" ) )
                Msg( "PBR_DIGEST material=%s digest=%s\n", name, digest );
        }
        auto *entry = pack.entries[index];
        Inputs input;
        Detail *pending = nullptr;
        const char *reason = nullptr;
        if ( !entry ) reason = "duplicate";
        else if ( V_stricmp( entry->GetString( "source_digest" ), digest ) ) reason = "source_mismatch";
        else if ( !ReadInputs( *entry, world, input ) ) reason = "invalid_inputs";
        else
        {
            if ( world && vmt.GetInt( "$ssbump" ) )
            {
                // Resolve the exact per-face Patch cube even when DX9 removed
                // the legacy ENVMAP. Both LDR and HDR sources were hashed above.
                const char *cube = vmt.GetString( "$envmap", "" );
                if ( !input.originalAlbedo || !input.normal || input.probe ||
                     V_strnicmp( cube, "maps/", 5 ) || !Relative( cube ) )
                    reason = "unsupported_ssbump";
                else input.probe = cube;
            }
            if ( !reason && !Bind( material, pack, input, pending ) ) reason = "unavailable_channel";
        }
        if ( reason )
        {
            Warning( "PBR_PACK material=%s root=%s reason=%s\n", name, pack.root, reason );
            continue;
        }
        if ( CommandLine()->FindParm( "-tracevpk" ) )
            Msg( "PBR_PACK material=%s root=%s digest=%s\n", name, pack.root, digest );
        return pending;
    }
    return nullptr;
}

void FinishDetail( IMaterial *material, Detail *&pending )
{
    if ( !pending ) return;
    auto *state = material ? Var( material, "$dx11pbrstate" ) : nullptr;
    if ( state && state->GetIntValue() )
    {
        Var( material, "$detail" )->SetTextureValue( pending->texture );
        Var( material, "$detailscale" )->SetFloatValue( pending->scale );
        Var( material, "$detailblendmode" )->SetIntValue( 0 );
        Var( material, "$detailblendfactor" )->SetFloatValue( pending->factor );
    }
    pending->texture->DecrementReferenceCount();
    delete pending;
    pending = nullptr;
}
}
