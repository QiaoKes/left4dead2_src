#pragma once
#include "native_backend.h"
#include "native_lifecycle.h"
#include "shaderapi/ishaderdevice.h"
#include "tier0/threadtools.h"

namespace DX11
{
// Retain the Source device ABI. Mesh, shader and state implementations must
// supply the remaining methods before ShaderDevice001 can be registered.
class NativeDeviceBase : public IShaderDevice, public IShaderAPI
{
public:
    static NativeDeviceBase *Instance() { return s_instance; }
    void ReleaseResources( bool managed = true ) override { m_resources.Release( *this, managed ); }
    void ReacquireResources() override { m_resources.Acquire( *this ); }
    void HandleThreadEvent( uint32 event ) override;
    bool IsUsingGraphics() const override;
    bool CanDownloadTextures() const override { return !IsDeactivated(); }
    bool SetMode( void *window, int adapter, const ShaderDeviceInfo_t &mode ) override;
    void ForceHardwareSync() override;
    ImageFormat GetNearestSupportedFormat( ImageFormat format, bool filter = true ) const override;
    ImageFormat GetNearestRenderTargetFormat( ImageFormat format ) const override;
    bool DoRenderTargetsNeedSeparateDepthBuffer() const override { return IsAAEnabled(); }
    int CreateTexture( int width, int height, int depth, ImageFormat format, int levels, int copies,
                       int flags, const char *name, const char *group ) override;
    void CreateTextures( int *handles, int count, int width, int height, int depth, ImageFormat format,
                         int levels, int copies, int flags, const char *name, const char *group ) override;
    int CreateDepthTexture( ImageFormat color, int width, int height, const char *name, bool sampleable ) override;
    void DeleteTexture( int handle ) override;
    bool IsTexture( int handle ) override;
    // The frozen PC residency query is unconditional (shaderapidx8.cpp:9652).
    bool IsTextureResident( int ) override { return true; }
    void ModifyTexture( int handle ) override;
    void TexImage2D( int level, int cubeFace, ImageFormat dstFormat, int zOffset, int width, int height,
                     ImageFormat srcFormat, bool srcIsTiled, void *imageData ) override;
    void TexSubImage2D( int level, int cubeFace, int xOffset, int yOffset, int zOffset, int width, int height,
                        ImageFormat srcFormat, int srcStride, bool srcIsTiled, void *imageData ) override;
    bool TexLock( int level, int face, int x, int y, int width, int height, CPixelWriter &writer ) override;
    void TexUnlock() override;
    void BindTexture( Sampler_t sampler, ShaderAPITextureHandle_t textureHandle ) override;
    void BindVertexTexture( VertexTextureSampler_t sampler, ShaderAPITextureHandle_t textureHandle ) override;
    void SetRenderTarget( ShaderAPITextureHandle_t colorTextureHandle = SHADER_RENDERTARGET_BACKBUFFER,
                          ShaderAPITextureHandle_t depthTextureHandle = SHADER_RENDERTARGET_DEPTHBUFFER ) override;
    void SetRenderTargetEx( int nRenderTargetID,
                            ShaderAPITextureHandle_t colorTextureHandle = SHADER_RENDERTARGET_BACKBUFFER,
                            ShaderAPITextureHandle_t depthTextureHandle = SHADER_RENDERTARGET_DEPTHBUFFER ) override;
    void SetViewports( int nCount, const ShaderViewport_t *pViewports ) override;
    int GetViewports( ShaderViewport_t *pViewports, int nMax ) const override;
    void BeginPass( StateSnapshot_t snapshot ) override;
    void RenderPass( const unsigned char *pInstanceCommandBuffer, int nPass, int nPassCount ) override;
    void ClearSnapshots() override;
    void SetFullScreenTextureHandle( int handle ) override { m_fullScreen = handle; }
    void Present() override;
    void HandleDeviceLost() override;
    void ChangeVideoMode( const ShaderDeviceInfo_t &mode ) override;
    void GetWindowSize( int &width, int &height ) const override;
    ImageFormat GetBackBufferFormat() const override { return m_format; }
    int GetCurrentAdapter() const override { return m_adapter; }
    int StencilBufferBits() const override { return m_format == IMAGE_FORMAT_UNKNOWN ? 0 : 8; }
    bool IsAAEnabled() const override { return m_mode.m_nAASamples > 1; }
    void SelectAdapter( int adapter ) { m_adapter = adapter; }
    void ShutdownMode();
    bool ApplyMode( void *window, int adapter, const ShaderDeviceInfo_t &mode, bool managerEntry );
    void GetBackBufferDimensions( int &width, int &height ) const override;
    // Both non-interactive front buffer operations are Xbox-only at 491f7e1.
    void EnableNonInteractiveMode( MaterialNonInteractiveMode_t, ShaderNonInteractiveInfo_t * ) override {}
    void RefreshFrontBufferNonInteractive() override {}
    void AcquireThreadOwnership() override { m_owner = ThreadGetCurrentId(); }
    void ReleaseThreadOwnership() override { m_owner = 0xffffffffu; }
    bool OnOwnerThread() const { return m_owner == ThreadGetCurrentId() && ThreadInMainThread(); }
    bool IsDeactivated() const;
    bool ResizeWindow( const ShaderDeviceInfo_t &mode );
    SourceRenderContext &RenderContext() { return Backend().RenderContext(); }
    const SourceRenderContext &RenderContext() const { return Backend().RenderContext(); }
protected:
    NativeDeviceBase() { Assert( !s_instance ); s_instance = this; }
    ~NativeDeviceBase() { if ( s_instance == this ) s_instance = nullptr; }
    virtual void ReleaseBuffers() = 0;
    virtual void RestoreBuffers() = 0;
    virtual bool OnDeviceInit() = 0;
    virtual void OnDeviceShutdown() = 0;
    void ResetState() { ResetRenderState( true ); }
    virtual void DiscardVertexBuffers() = 0;
    void OtherAppInitializing( bool active );
    virtual void EvictManagedResourcesInternal() = 0;
private:
    inline static NativeDeviceBase *s_instance = nullptr;
    friend class ResourceLifecycle;
    friend class ModeTransition;
    friend class DeviceSuspension;
    void Suspend( bool managed );
    bool CanResume() const;
    bool Resume( bool replace );
    void CheckDeviceLost();
    bool ReleaseForReplacement();
    bool CanReplaceDevice() const { return m_resources.CanResize(); }
    void CloseDevice();
    bool StartDevice();
    bool RestoreAfterReplacement() { return m_resources.Acquire( *this ); }
    void Post( uint32 event );
    void DrainSync();
    void ReleaseMaterials( int flags );
    void ReleaseTargets( bool managed );
    bool RestoreTargetsAndSync();
    void RestoreMaterials();
    std::atomic<ThreadId_t> m_owner{ ThreadGetCurrentId() };
    ResourceLifecycle m_resources;
    ModeTransition m_transition;
    DeviceSuspension m_suspension;
    ShaderDeviceInfo_t m_mode, m_pendingMode;
    bool m_modePending = false, m_otherApp = false, m_minimized = false;
    bool m_resuming = false, m_reportedPartialLoss = false;
    int m_windowWidth = 0, m_windowHeight = 0;
    void *m_window = nullptr;
    int m_fullScreen = INVALID_SHADERAPI_TEXTURE_HANDLE;
    int m_adapter = -1;
    ImageFormat m_format = IMAGE_FORMAT_UNKNOWN;
    bool m_apiStarted = false;
    bool m_resizing = false, m_resizeRetry = false;
};
}
