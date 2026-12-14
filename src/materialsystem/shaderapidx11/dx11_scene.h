#pragma once
class VMatrix;
struct ID3D11PixelShader;
namespace DX11
{
enum class SceneVariant { World, Model, Pbr, WorldPbr };
void SceneMarker( unsigned frame, const char *name, const VMatrix &view, const VMatrix &projection );
ID3D11PixelShader *SceneShader( SceneVariant variant, bool projected );
bool SceneIbl();
bool SceneShadowFilter();
unsigned SceneDebugMode();
void ReleaseSceneBuffers();
}
