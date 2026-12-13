// The shader initialization owns validation and loading. Resolve current GPU
// handles from material-owned textures so refresh/device reset cannot stale them.
void ScenePbrMaterial( IMaterial *material, DX11::PbrDraw &draw )
{
    auto *state = UIParameter( material, "$dx11pbrstate" );
    const int mask = state ? state->GetIntValue() : 0;
    if ( !( mask & 1 ) ) return;
    auto texture = [material]( const char *name ) {
        return UITextureParameter( material, UIParameter( material, name ), "$frame" );
    };
    const auto *base = texture( "$pbrbasecolor" );
    const auto *normal = ( mask & 2 ) ? texture( "$pbrnormal" ) : nullptr;
    const auto *orm = ( mask & 4 ) ? texture( "$pbrorm" ) : nullptr;
    const auto *roughnessMap = ( mask & 8 ) ? texture( "$pbrroughnessmap" ) : nullptr;
    if ( !base || ( ( mask & 2 ) && !normal ) || ( ( mask & 4 ) && !orm ) ||
         ( ( mask & 8 ) && !roughnessMap ) || ( orm && roughnessMap ) ) return;
    draw.name = material->GetName();
    draw.base = base;
    draw.normal = normal;
    draw.orm = orm;
    draw.roughnessMap = roughnessMap;
    draw.bc5 = ( mask & 16 ) != 0;
    if ( !orm )
    {
        if ( !roughnessMap ) draw.roughness = UIFloat( material, "$pbrroughness", 0.5f );
        draw.metallic = UIFloat( material, "$pbrmetallic", 0.f );
    }
}
