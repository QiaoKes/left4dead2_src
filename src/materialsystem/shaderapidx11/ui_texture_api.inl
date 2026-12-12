    bool CanDownloadTextures() const override { return DX11::Ready(); }
    int MaxTextureDepth() const override { return 1; }

    ImageFormat GetNearestSupportedFormat( ImageFormat format, bool = true ) const override
    {
        return format == IMAGE_FORMAT_BGR888 || format == IMAGE_FORMAT_RGB888 ? IMAGE_FORMAT_BGRA8888 : format;
    }

    ShaderAPITextureHandle_t CreateTexture( int width, int height, int depth, ImageFormat format,
                                            int levels, int, int flags, const char *, const char * ) override
    {
        if ( width < 1 || height < 1 )
            return INVALID_SHADERAPI_TEXTURE_HANDLE;
        auto *entry = new UITextureRecord;
        entry->width = width;
        entry->height = height;
        entry->format = format;
        entry->levels = levels > 0 ? levels : ImageLoader::GetNumMipMapLevels( width, height );
        entry->flags = flags;
        entry->samplerFlags = ( flags & TEXTURE_CREATE_UNFILTERABLE_OK ) ? TEXTUREFLAGS_POINTSAMPLE : 0;
        if ( !s_freeUIHandles.Count() )
            return s_uiTextures.AddToTail( entry ) + 1;
        const int handle = s_freeUIHandles.Tail();
        s_freeUIHandles.RemoveMultipleFromTail( 1 );
        s_uiTextures[handle - 1] = entry;
        return handle;
    }

    void CreateTextures( ShaderAPITextureHandle_t *handles, int count, int width, int height, int depth,
                         ImageFormat format, int levels, int copies, int flags,
                         const char *name, const char *group ) override
    {
        for ( int i = 0; i < count; ++i )
            handles[i] = CreateTexture( width, height, depth, format, levels, copies, flags, name, group );
    }

    ShaderAPITextureHandle_t CreateDepthTexture( ImageFormat format, int w, int h, const char *name, bool ) override
    {
        return CreateTexture( w, h, 1, format, 1, 1, TEXTURE_CREATE_DEPTHBUFFER, name, nullptr );
    }

    void DeleteTexture( ShaderAPITextureHandle_t handle ) override
    {
        if ( auto *entry = UIRecord( handle ) )
        {
            if ( s_modifyTexture == handle )
                s_modifyTexture = INVALID_SHADERAPI_TEXTURE_HANDLE;
            if ( s_lightmapLock.handle == handle )
                s_lightmapLock = {};
            delete entry;
            s_uiTextures[handle - 1] = nullptr;
            s_freeUIHandles.AddToTail( handle );
        }
    }

    bool IsTexture( ShaderAPITextureHandle_t handle ) override { return UIRecord( handle ) != nullptr; }
    bool IsTextureResident( ShaderAPITextureHandle_t handle ) override { return UITexture( handle ) != nullptr; }
    void ModifyTexture( ShaderAPITextureHandle_t handle ) override { s_modifyTexture = handle; }

    bool TexLock( int level, int face, int x, int y, int width, int height, CPixelWriter &writer ) override
    {
        return !level && !face && LockLightmapPage( x, y, width, height, writer );
    }

    void TexUnlock() override { UnlockLightmapPage(); }

    void TexImage2D( int level, int face, ImageFormat, int z, int width, int height,
                     ImageFormat format, bool tiled, void *pixels ) override
    {
        if ( !face && !z && !tiled )
            UIWriteTexture( level, 0, 0, width, height, format, 0, pixels );
    }

    void TexSubImage2D( int level, int face, int x, int y, int z, int width, int height,
                        ImageFormat format, int stride, bool tiled, void *pixels ) override
    {
        if ( !face && !z && !tiled )
            UIWriteTexture( level, x, y, width, height, format, stride, pixels );
    }

    void TexWrap( ShaderTexCoordComponent_t coord, ShaderTexWrapMode_t mode ) override
    {
        auto *entry = UIRecord( s_modifyTexture );
        if ( !entry || coord == SHADER_TEXCOORD_U )
            return;
        const int flag = coord == SHADER_TEXCOORD_S ? TEXTUREFLAGS_CLAMPS : TEXTUREFLAGS_CLAMPT;
        entry->samplerFlags &= ~( flag | TEXTUREFLAGS_BORDER );
        if ( mode == SHADER_TEXWRAPMODE_CLAMP )
            entry->samplerFlags |= flag;
        if ( mode == SHADER_TEXWRAPMODE_BORDER )
            entry->samplerFlags |= TEXTUREFLAGS_BORDER;
    }

    void TexMinFilter( ShaderTexFilterMode_t filter ) override
    {
        auto *entry = UIRecord( s_modifyTexture );
        if ( !entry )
            return;
        entry->samplerFlags &= ~( TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_ANISOTROPIC );
        if ( filter == SHADER_TEXFILTERMODE_NEAREST || filter == SHADER_TEXFILTERMODE_NEAREST_MIPMAP_NEAREST )
            entry->samplerFlags |= TEXTUREFLAGS_POINTSAMPLE;
        else if ( filter == SHADER_TEXFILTERMODE_LINEAR_MIPMAP_LINEAR )
            entry->samplerFlags |= TEXTUREFLAGS_TRILINEAR;
        else if ( filter == SHADER_TEXFILTERMODE_ANISOTROPIC )
            entry->samplerFlags |= TEXTUREFLAGS_ANISOTROPIC;
    }
