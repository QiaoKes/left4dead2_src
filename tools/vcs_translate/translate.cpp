#include "offline.h"
#include "binding.h"

static void translate( ID3D11Device &device, const fs::path &source )
{
    const auto hlsl = fs::path( source ).replace_extension( ".hlsl" );
    const auto cso = fs::path( source ).replace_extension( ".cso" );
    // A failed rerun must never leave a stale candidate for the draw test.
    fs::remove( cso );
    fs::remove( hlsl );

    const auto size = fs::file_size( source );
    if ( size < 8 || size > 1024 * 1024 || size % 4 )
        throw std::runtime_error( "Invalid D3D9 token length" );
    std::vector<unsigned char> bytes( size );
    if ( !std::ifstream( source, std::ios::binary ).read( reinterpret_cast<char *>( bytes.data() ), size ) )
        throw std::runtime_error( "Cannot read bytecode" );
    if ( bytes[3] != 0xff || bytes[2] < 0xfe || ( bytes[1] != 2 && bytes[1] != 3 ) ||
         memcmp( bytes.data() + size - 4, "\xff\xff\0\0", 4 ) )
        throw std::runtime_error( "Expected SM2/3 bytecode with END" );

    std::unique_ptr<const MOJOSHADER_parseData, decltype( &MOJOSHADER_freeParseData )> parsed(
        MOJOSHADER_parse( "hlsl", "main", bytes.data(), static_cast<unsigned>( size ),
                          nullptr, 0, nullptr, 0, nullptr, nullptr, nullptr ), MOJOSHADER_freeParseData );
    if ( parsed->error_count )
        throw std::runtime_error( parsed->errors[0].error );
    const auto text = vcs_translate::adapt_bindings( *parsed );
    write_file( hlsl, text.data(), text.size() );

    const bool vertex = parsed->shader_type == MOJOSHADER_TYPE_VERTEX;
    auto code = compile_sm5( text, vertex );
    const auto data = code->GetBufferPointer();
    const auto length = code->GetBufferSize();
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    if ( FAILED( vertex ? device.CreateVertexShader( data, length, nullptr, &vs )
                        : device.CreatePixelShader( data, length, nullptr, &ps ) ) )
        throw std::runtime_error( "WARP rejected SM5" );

    save_sm5( cso, *code.Get() );
}

int wmain( int argc, wchar_t **argv )
try
{
    if ( argc != 2 || !fs::is_directory( argv[1] ) )
        throw std::runtime_error( "Usage: vcs_translate <directory-of-bin-files>" );
    std::vector<fs::path> inputs;
    for ( const auto &entry : fs::directory_iterator( argv[1] ) )
        if ( entry.path().extension() == ".bin" && entry.is_regular_file() )
            inputs.push_back( entry.path() );
    if ( inputs.empty() )
        throw std::runtime_error( "No *.bin inputs" );
    std::sort( inputs.begin(), inputs.end() );

    ComPtr<ID3D11Device> device;
    if ( FAILED( D3D11CreateDevice( nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                    D3D11_SDK_VERSION, &device, nullptr, nullptr ) ) )
        throw std::runtime_error( "WARP initialization failed" );
    size_t passed = 0;
    for ( const auto &path : inputs )
    {
        try
        {
            translate( *device.Get(), path );
            ++passed;
        }
        catch ( const std::exception &error )
        {
            std::cerr << path.filename() << ": " << error.what() << '\n';
        }
    }
    std::cout << "SM5 compiled and created on WARP: " << passed << "/" << inputs.size() << '\n';
    return passed == inputs.size() ? 0 : 1;
}
catch ( const std::exception &error )
{
    std::cerr << error.what() << '\n';
    return 2;
}
