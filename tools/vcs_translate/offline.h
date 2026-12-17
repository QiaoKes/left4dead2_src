#pragma once
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <vector>
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

static void write_file( const fs::path &path, const void *bytes, size_t length )
{
    std::ofstream file;
    file.exceptions( std::ios::badbit | std::ios::failbit );
    file.open( path, std::ios::binary );
    file.write( static_cast<const char *>( bytes ), length );
    file.close();
}


static ComPtr<ID3DBlob> compile_sm5( const std::string &text, bool vertex )
{
    ComPtr<ID3DBlob> code, errors;
    if ( FAILED( D3DCompile( text.data(), text.size(), "translated", nullptr, nullptr, "main",
                             vertex ? "vs_5_0" : "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3,
                             0, &code, &errors ) ) )
        throw std::runtime_error( errors ? static_cast<char *>( errors->GetBufferPointer() ) : "FXC failed" );

    return code;
}

static void save_sm5( const fs::path &cso, ID3DBlob &blob )
{
    auto temp = cso;
    temp += ".tmp";
    write_file( temp, blob.GetBufferPointer(), blob.GetBufferSize() );
    fs::rename( temp, cso );
}
