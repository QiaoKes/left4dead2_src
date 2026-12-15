#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <bzlib.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <vector>
#include "native_sm5.h"

namespace DX11
{
namespace
{
using U32 = std::uint32_t;
using Bytes = std::vector<unsigned char>;

// See scripts/shader_pack.py. The first 32 bytes and entire body are hashed.
// Version covers both the binary layout and Source register/semantic ABI.
struct Header
{
    char magic[8];
    U32 version, names, rows, codes, blocks, compressed;
    unsigned char digest[32];
};
struct Variant
{
    U32 flags, fixed, dynamic, code;
    U32 NameOffset() const { return flags >> 2; }
    bool Vertex() const { return ( flags & 2 ) != 0; }
};
struct Code { U32 block, offset, length; };
struct Size { U32 raw, packed; };
static_assert( sizeof( Header ) == 64 && sizeof( Variant ) == 16 && sizeof( Code ) == 12 && sizeof( Size ) == 8 );

struct Block
{
    std::once_flag once;
    Bytes data;
    Size size{};
    size_t start = 0;
};

bool VerifyDigest( const Header &header, std::span<const unsigned char> bytes )
{
    BCRYPT_HASH_HANDLE hash = nullptr;
    if ( BCryptCreateHash( BCRYPT_SHA256_ALG_HANDLE, &hash, nullptr, 0, nullptr, 0, 0 ) < 0 ) return false;
    unsigned char digest[32]{};
    // BCrypt's input pointers predate const-correctness.
    auto *input = const_cast<unsigned char *>( bytes.data() );
    bool ok = BCryptHashData( hash, input, 32, 0 ) >= 0 &&
              BCryptHashData( hash, input + 64, ULONG( bytes.size() - 64 ), 0 ) >= 0 &&
              BCryptFinishHash( hash, digest, sizeof( digest ), 0 ) >= 0 &&
              !std::memcmp( digest, header.digest, sizeof( digest ) );
    BCryptDestroyHash( hash );
    return ok;
}

class Archive
{
    std::vector<Variant> rows;
    std::vector<Code> codes;
    std::unique_ptr<Block[]> blocks;
    Bytes names, payload;

    const char *Name( const Variant &v ) const
    {
        return reinterpret_cast<const char *>( names.data() + v.NameOffset() );
    }

    int Compare( const Variant &v, bool vertex, const char *name, int fixed, int dynamic ) const
    {
        int order = int( v.Vertex() ) - int( vertex );
        if ( !order ) order = _stricmp( Name( v ), name );
        if ( !order ) order = int( v.fixed ) - fixed;
        if ( !order ) order = int( v.dynamic ) - dynamic;
        return order;
    }

public:
    bool Open( std::span<const unsigned char> bytes )
    {
        Header h{};
        if ( bytes.size() < sizeof( h ) || bytes.size() > MaxSize ) return false;
        std::memcpy( &h, bytes.data(), sizeof( h ) );
        if ( std::memcmp( h.magic, "L4D2SM5", 8 ) || h.version != 1 || !h.names || !h.blocks ||
             h.blocks > h.codes || h.codes > h.rows || h.blocks > 32768 ||
             sizeof( h ) + h.names + sizeof( Variant ) * h.rows + sizeof( Code ) * h.codes +
             sizeof( Size ) * h.blocks + h.compressed != bytes.size() || !VerifyDigest( h, bytes ) )
            return false;
        // The name pool has variable length. Copy the records to aligned storage.
        bytes = bytes.subspan( sizeof( h ) );
        names.assign( bytes.begin(), bytes.begin() + h.names );
        if ( names.back() != 0 ) return false;
        bytes = bytes.subspan( h.names );
        rows.resize( h.rows );
        std::memcpy( rows.data(), bytes.data(), sizeof( Variant ) * h.rows );
        bytes = bytes.subspan( sizeof( Variant ) * h.rows );
        codes.resize( h.codes );
        std::memcpy( codes.data(), bytes.data(), sizeof( Code ) * h.codes );
        bytes = bytes.subspan( sizeof( Code ) * h.codes );
        blocks = std::make_unique<Block[]>( h.blocks );
        size_t packed = 0;
        for ( U32 i = 0; i < h.blocks; ++i )
        {
            auto &b = blocks[i];
            std::memcpy( &b.size, bytes.data(), sizeof( Size ) );
            bytes = bytes.subspan( sizeof( Size ) );
            if ( !b.size.raw || b.size.raw > 128 * 1024 || !b.size.packed ) return false;
            b.start = packed;
            packed += b.size.packed;
        }
        if ( packed != bytes.size() ) return false;
        payload.assign( bytes.begin(), bytes.end() );
        for ( const auto &c : codes )
        {
            if ( c.block >= h.blocks || c.length < 36 || ( ( c.offset | c.length ) & 3 ) ||
                 size_t( c.offset ) + c.length > blocks[c.block].size.raw ) return false;
        }
        const Variant *prev = nullptr;
        for ( const auto &v : rows )
        {
            U32 offset = v.NameOffset();
            if ( v.code >= h.codes || v.fixed > INT_MAX || v.dynamic > INT_MAX ||
                 offset >= h.names || !names[offset] || ( offset && names[offset-1] ) ) return false;
            if ( prev && Compare( *prev, v.Vertex(), Name( v ), v.fixed, v.dynamic ) >= 0 ) return false;
            prev = &v;
        }
        return true;
    }

    SM5Bytecode Resolve( const Variant &v )
    {
        const auto &c = codes[v.code];
        auto &block = blocks[c.block];
        // Program caches use bytecode addresses as keys. Never relocate a
        // decoded block, even when releasing the D3D device.
        std::call_once( block.once, [&] {
            unsigned int length = block.size.raw;
            block.data.resize( length );
            if ( BZ2_bzBuffToBuffDecompress( reinterpret_cast<char *>( block.data.data() ), &length,
                     reinterpret_cast<char *>( payload.data() + block.start ), block.size.packed, 0, 0 ) != BZ_OK ||
                 length != block.size.raw ) block.data.clear();
        } );
        if ( block.data.empty() ) return {};
        const auto *data = block.data.data() + c.offset;
        U32 size = 0;
        std::memcpy( &size, data + 24, sizeof( size ) );
        if ( std::memcmp( data, "DXBC", 4 ) || size != c.length ) return {};
        return { data, c.length, ( v.flags & 1 ) != 0 };
    }

    SM5Bytecode Find( bool vertex, const char *name, int fixed, int dynamic )
    {
        // Only Current() performs lookups. Its validated rows and decoded blocks
        // live for the lifetime of the module. Never cache caller-owned strings.
        struct Hit { const Variant *row; SM5Bytecode code; };
        static thread_local Hit recent[2][256]{};
        U32 hash = U32( fixed ) * 2654435761u + U32( dynamic ) * 2246822519u;
        for ( const char *p = name; *p; ++p ) hash = ( hash ^ U32( *p ) ) * 16777619u;
        Hit &hit = recent[vertex][hash >> 24];
        if ( hit.row && hit.row->fixed == U32( fixed ) && hit.row->dynamic == U32( dynamic ) &&
             std::strcmp( Name( *hit.row ), name ) == 0 ) return hit.code;
        auto it = std::lower_bound( rows.begin(), rows.end(), name, [&]( const auto &v, const char *key ) {
            return Compare( v, vertex, key, fixed, dynamic ) < 0;
        } );
        if ( it == rows.end() || Compare( *it, vertex, name, fixed, dynamic ) ) return {};
        hit = { &*it, Resolve( *it ) };
        return hit.code;
    }

    bool ValidateAll()
    {
        for ( const auto &v : rows )
            if ( !Resolve( v ).data ) return false;
        return true;
    }

    static constexpr size_t MaxSize = 512u * 1024 * 1024;
};

std::unique_ptr<Archive> Load()
{
    // Resolve against this DLL (or render_tests.exe), never the current
    // working directory, game search paths, or a mounted addon.
    HMODULE module = nullptr;
    static const int anchor = 0;
    if ( !GetModuleHandleExW( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             reinterpret_cast<LPCWSTR>( &anchor ), &module ) ) return {};
    wchar_t file[32768];
    DWORD length = GetModuleFileNameW( module, file, DWORD( std::size( file ) ) );
    if ( !length || length >= std::size( file ) ) return {};
    auto path = std::filesystem::path( file ).parent_path() / L"shaders" / L"dx11_sm5.bin";
    std::ifstream stream( path, std::ios::binary | std::ios::ate );
    auto size = stream.tellg();
    if ( size <= 0 || size > std::streamoff( Archive::MaxSize ) ) return {};
    Bytes bytes( static_cast<size_t>( size ) );
    if ( !stream.seekg( 0 ).read( reinterpret_cast<char *>( bytes.data() ), bytes.size() ) ) return {};
    auto result = std::make_unique<Archive>();
    if ( !result->Open( bytes ) ) return {};
    return result;
}

Archive *Current()
{
    static auto archive = Load();
    return archive.get();
}
}

bool EnsureSM5() { return Current() != nullptr; }

bool ValidateSM5( std::span<const unsigned char> bytes )
{
    Archive archive;
    return archive.Open( bytes ) && archive.ValidateAll();
}

SM5Bytecode FindSM5( bool vertex, const char *program, int staticIndex, int dynamicIndex )
{
    if ( !program || staticIndex < 0 || dynamicIndex < 0 ) return {};
    auto *archive = Current();
    return archive ? archive->Find( vertex, program, staticIndex, dynamicIndex ) : SM5Bytecode{};
}
}
