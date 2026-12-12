#pragma once

class IMaterial;
class IBaseFileSystem;

// Temporary single-threaded preview entry. Keep it separate from IShaderAPI's ABI.
#define SHADER_PREVIEW_VERSION "ShaderMaterialPreview001"
class IShaderPreview
{
public:
    virtual bool Load( IMaterial *background, IMaterial *overlay, IBaseFileSystem *files ) = 0;
    virtual bool Draw() = 0;
    virtual bool SaveSnapshot( IBaseFileSystem *files ) = 0;
};
