#pragma once
class VMatrix;
struct ID3D11PixelShader;
namespace DX11
{
enum class SceneVariant { World, Model, Pbr };
void SceneMarker( unsigned frame, const char *name, const VMatrix &view, const VMatrix &projection );
ID3D11PixelShader *SceneShader( SceneVariant variant, bool projected );
void ReleaseSceneBuffers();
}
