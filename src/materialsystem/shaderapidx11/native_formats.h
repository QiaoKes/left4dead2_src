#pragma once

namespace DX11
{
// Format capabilities queried on the selected hardware adapter. The legacy
// profile translates these into inputs for the shared material decisions.
struct FormatSupport
{
    bool bc1Srgb, bgraSrgb, vertexR32, rgba16, rgba16f, blend16f, blend32f;
    bool rgb565, depth16, depth24;
};
}
