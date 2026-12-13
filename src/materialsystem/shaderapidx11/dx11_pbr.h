#pragma once

namespace DX11
{
class Texture;

struct PbrDraw
{
    const Texture *base = nullptr, *normal = nullptr, *orm = nullptr, *environment = nullptr;
    const Texture *roughnessMap = nullptr;
    bool bc5 = false;
    float roughness = 0.5f, metallic = 0, envScale = 1;
    const char *name = nullptr;
};
}
