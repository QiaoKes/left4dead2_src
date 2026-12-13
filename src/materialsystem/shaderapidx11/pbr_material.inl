// The shader initialization owns validation and loading. Resolve current GPU
// handles from material-owned textures so refresh/device reset cannot stale them.
void ScenePbrMaterial( IMaterial *material, DX11::ModelDraw &draw )
{
    if ( draw.skinned || V_stricmp( material->GetShaderName(), "VertexLitGeneric" ) ) return;
    auto *state = UIParameter( material, "$dx11pbrstate" );
    const int mask = state ? state->GetIntValue() : 0;
    if ( !( mask & 1 ) ) return;
    auto texture = [material]( const char *name ) {
        return UITextureParameter( material, UIParameter( material, name ), "$frame" );
    };
    const auto *base = texture( "$pbrbasecolor" );
    const auto *normal = ( mask & 2 ) ? texture( "$pbrnormal" ) : nullptr;
    const auto *orm = ( mask & 4 ) ? texture( "$pbrorm" ) : nullptr;
    if ( !base || ( ( mask & 2 ) && !normal ) || ( ( mask & 4 ) && !orm ) ) return;
    draw.pbrBase = base;
    draw.pbrNormal = normal;
    draw.pbrOrm = orm;
    if ( !orm )
    {
        draw.pbrRoughness = UIFloat( material, "$pbrroughness", 0.5f );
        draw.pbrMetallic = UIFloat( material, "$pbrmetallic", 0.f );
    }
}
