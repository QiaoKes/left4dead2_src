#include "offline.h"
#include "link.h"

static std::string read_file( const fs::path &path )
{
    const auto size = fs::file_size( path );
    if ( !size || size > 16 * 1024 * 1024 )
        throw std::runtime_error( "Unexpected file length" );
    std::string data( size, '\0' );
    if ( !std::ifstream( path, std::ios::binary ).read( data.data(), size ) )
        throw std::runtime_error( "Read failed" );
    return data;
}

using Signature = std::vector<D3D11_SIGNATURE_PARAMETER_DESC>;

static ComPtr<ID3D11ShaderReflection> reflect( const void *bytes, size_t size, bool vertex, Signature &sig )
{
    ComPtr<ID3D11ShaderReflection> shader;
    D3D11_SHADER_DESC desc{};
    if ( FAILED( D3DReflect( bytes, size, IID_PPV_ARGS( &shader ) ) ) ||
         FAILED( shader->GetDesc( &desc ) ) ||
         D3D11_SHVER_GET_TYPE( desc.Version ) != ( vertex ? D3D11_SHVER_VERTEX_SHADER : D3D11_SHVER_PIXEL_SHADER ) )
        throw std::runtime_error( "Unexpected shader stage or invalid DXBC" );
    sig.resize( vertex ? desc.OutputParameters : desc.InputParameters );
    for ( UINT i = 0; i < sig.size(); ++i )
    {
        if ( FAILED( vertex ? shader->GetOutputParameterDesc( i, &sig[i] )
                            : shader->GetInputParameterDesc( i, &sig[i] ) ) )
            throw std::runtime_error( "Cannot reflect signature" );
    }
    // Signature semantic name pointers belong to the reflection object.
    return shader;
}

static void verify( const Signature &outputs, ID3DBlob &code )
{
    Signature inputs;
    auto ps = reflect( code.GetBufferPointer(), code.GetBufferSize(), false, inputs );
    for ( const auto &in : inputs )
    {
        if ( in.SystemValueType == D3D_NAME_IS_FRONT_FACE ) continue;
        auto matches = [&]( const auto &out ) {
            // ReadWriteMask denotes READ lanes on PS input and NEVER WRITTEN lanes on VS output.
            return !_stricmp( out.SemanticName, in.SemanticName ) && out.SemanticIndex == in.SemanticIndex &&
                   out.Register == in.Register && out.ComponentType == in.ComponentType &&
                   out.SystemValueType == in.SystemValueType && ( in.Mask & ~out.Mask ) == 0 &&
                   ( in.ReadWriteMask & out.ReadWriteMask ) == 0;
        };
        if ( std::none_of( outputs.begin(), outputs.end(), matches ) )
            throw std::runtime_error( std::string( "VS output mismatch for " ) + in.SemanticName +
                                      std::to_string( in.SemanticIndex ) + " at v" + std::to_string( in.Register ) );
    }
}

int wmain( int argc, wchar_t **argv )
try
{
    if ( argc != 4 || fs::path( argv[1] ).extension() != ".hlsl" )
        throw std::runtime_error( "Usage: vcs_link <vs.hlsl> <ps-folder> <new-output-folder>" );
    auto vsText = read_file( argv[1] );
    auto vsCode = read_file( fs::path( argv[1] ).replace_extension( ".cso" ) );
    Signature outputs;
    auto vs = reflect( vsCode.data(), vsCode.size(), true, outputs );
    std::vector<fs::path> inputs;
    for ( const auto &entry : fs::directory_iterator( argv[2] ) )
        if ( entry.path().extension() == ".hlsl" && entry.is_regular_file() )
            inputs.push_back( entry.path() );
    if ( inputs.empty() || !fs::create_directories( argv[3] ) )
        throw std::runtime_error( "No PS sources or output already exists" );
    std::sort( inputs.begin(), inputs.end() );
    size_t passed = 0;
    for ( const auto &path : inputs )
    {
        try
        {
            auto text = vcs_translate::link_inputs( vsText, read_file( path ) );
            auto code = compile_sm5( text, false );
            verify( outputs, *code.Get() );
            auto dest = fs::path( argv[3] ) / path.filename();
            write_file( dest, text.data(), text.size() );
            save_sm5( dest.replace_extension( ".cso" ), *code.Get() );
            ++passed;
        }
        catch ( const std::exception &error )
        {
            std::cerr << path.filename() << ": " << error.what() << '\n';
        }
    }
    std::cout << "SM5 signatures matched: " << passed << "/" << inputs.size() << '\n';
    return passed == inputs.size() ? 0 : 1;
}
catch ( const std::exception &error )
{
    std::cerr << error.what() << '\n';
    return 2;
}
