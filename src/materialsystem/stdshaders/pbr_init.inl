	void InitPbr( IMaterialVar **params, bool studio )
	{
		// Never trust a VMT-supplied cache value. Material reload rebuilds this mask.
		params[DX11PBRSTATE]->SetIntValue( 0 );
#if defined( _WIN64 )
		if ( !DX11Quality::Pbr() || !params[PBRVERSION]->GetIntValue() ) return;
		static const bool nativeDX11 = Sys_GetFactory( "shaderapidx11.dll" ) != nullptr;
		if ( !nativeDX11 ) return;
		IMaterial *owner = params[PBRVERSION]->GetOwningMaterial();
		if ( !owner ) return;
		const char *name = owner->GetName();
		auto reject = [name]( const char *reason ) {
			// Only failure keys survive material reloads, never texture or material pointers.
			static CUtlSymbolTable reported( 0, 16, true );
			static CThreadFastMutex lock;
			char key[MAX_PATH + 64];
			V_snprintf( key, sizeof( key ), "%s:%s", reason, name );
			{
				AUTO_LOCK( lock );
				if ( reported.Find( key ).IsValid() || reported.GetNumStrings() >= 4096 ) return;
				reported.AddString( key );
			}
			Warning( "DX11_PBR fallback=%s reason=%s\n", name, reason );
		};
		if ( params[PBRVERSION]->GetFloatValue() != 1.f ) return reject( "version" );
		if ( owner->HasProxy() || IS_FLAG_SET( MATERIAL_VAR_DECAL ) ||
			 IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT ) || IS_FLAG_SET( MATERIAL_VAR_ALPHATEST ) || IS_FLAG_SET( MATERIAL_VAR_ADDITIVE ) ||
			 ( !params[BASETEXTURETRANSFORM]->MatrixIsIdentity() &&
			   ( studio || !DX11::IsWorldUvScale( params[BASETEXTURETRANSFORM]->GetMatrixValue().Base() ) ) ) ||
			 !params[BUMPTRANSFORM]->MatrixIsIdentity() ||
			 !SupportsPbr( params ) ||
			 !params[BASETEXTURE]->IsTexture() || params[BASETEXTURE]->GetTextureValue()->GetNumAnimationFrames() != 1 )
			return reject( "unsupported_material" );
		auto scalar = [params]( int i ) {
			const auto type = params[i]->GetType();
			const float value = params[i]->GetFloatValue();
			return ( type == MATERIAL_VAR_TYPE_FLOAT || type == MATERIAL_VAR_TYPE_INT ) && value >= 0 && value <= 1;
		};
		const bool orm = params[PBRORM]->IsDefined();
		const bool roughnessMap = params[PBRROUGHNESSMAP]->IsDefined();
		if ( orm && roughnessMap ) return reject( "orm_and_roughness_map" );
		if ( !orm && ( ( !roughnessMap && !scalar( PBRROUGHNESS ) ) || !scalar( PBRMETALLIC ) ) )
			return reject( "scalar" );
		// Pack selection precedes legacy texture loading. Share the actual resolved
		// texture here, including on reload, and validate it like any other input.
		if ( params[DX11ORIGINALALBEDO]->GetIntValue() )
			params[PBRBASECOLOR]->SetTextureValue( params[BASETEXTURE]->GetTextureValue() );
		int mask = 0;
		for ( int i = PBRBASECOLOR; i <= PBRROUGHNESSMAP; ++i )
		{
			if ( !params[i]->IsDefined() && i != PBRBASECOLOR ) continue;
			if ( !params[i]->IsTexture() )
			{
				if ( params[i]->GetType() != MATERIAL_VAR_TYPE_STRING || !*params[i]->GetStringValue() )
					return reject( params[i]->GetName() );
				LoadTexture( i, i == PBRBASECOLOR ? TEXTUREFLAGS_SRGB : 0 );
			}
			ITexture *texture = params[i]->IsTexture() ? params[i]->GetTextureValue() : nullptr;
			if ( !texture || texture->IsError() || texture->IsVolumeTexture() || texture->IsCubeMap() ||
				 texture->IsRenderTarget() || texture->IsProcedural() || texture->GetNumAnimationFrames() != 1 ||
				 texture->GetActualWidth() <= 0 || texture->GetActualHeight() <= 0 )
				return reject( params[i]->GetName() );
			const ImageFormat format = texture->GetImageFormat();
			if ( ( format == IMAGE_FORMAT_ATI1N ) != ( i == PBRROUGHNESSMAP ) ||
				 ( format == IMAGE_FORMAT_ATI2N && i != PBRNORMAL ) )
				return reject( params[i]->GetName() );
			if ( format == IMAGE_FORMAT_ATI2N ) mask |= 16;
			mask |= 1 << ( i - PBRBASECOLOR );
		}
		// BSP reconstructs the tangent frame from UV derivatives.
		if ( studio && DX11Quality::Ibl() ) SET_FLAGS2( MATERIAL_VAR2_USES_ENV_CUBEMAP );
		if ( studio && ( mask & 2 ) ) SET_FLAGS2( MATERIAL_VAR2_NEEDS_TANGENT_SPACES );
		params[DX11PBRSTATE]->SetIntValue( mask );
#endif
	}
