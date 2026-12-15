#pragma once
#include <vector>

namespace RenderCapture
{
inline bool InputsEnabled()
{
    static const bool enabled = CommandLine()->FindParm("-captureinputs") &&
        CommandLine()->FindParm("-localbaseline") && CommandLine()->FindParm("-insecure") &&
        CommandLine()->FindParm("-rendercapture");
    return enabled;
}
inline bool CaptureInputs() { return armed && InputsEnabled(); }

// Only the live vertex attributes for the two supported Unlit shader pairs.
struct InputVertex
{
    float xyz[3];
    unsigned char bgra[4];
    float uv[2];
};
static_assert( sizeof( InputVertex ) == 24 );
struct ModelVertex
{
    float xyz[3], normal[3], uv[2];
};
static_assert( sizeof( ModelVertex ) == 32 );
struct Geometry
{
    std::vector<InputVertex> vertices;
    std::vector<ModelVertex> model;
    std::vector<unsigned short> indices;
    unsigned firstIndex = 0;
    int firstVertex = 0;

    void Clear()
    {
        vertices.clear();
        model.clear();
        indices.clear();
    }
};
}
