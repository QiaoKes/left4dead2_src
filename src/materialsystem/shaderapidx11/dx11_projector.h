#pragma once
namespace DX11
{
class Texture;

// Mirrors ProjectorData in flashlight.hlsli. The projector is already a
// Source column-vector transform. Do not transpose it like the mesh MVP.
struct ProjectorData
{
    float worldToTexture[16]{};
    float originRange[4]{};
    float attenuation[4]{};
    float colorEnabled[4]{};
};
static_assert( sizeof( ProjectorData ) == 112 );

struct Projector
{
    ProjectorData data;
    const Texture *cookie = nullptr;
    bool Active() const { return data.colorEnabled[3] != 0; }
};
}
