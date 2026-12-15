#pragma once
#include "native_backend.h"
#include "native_lifecycle.h"
#include "shaderapi/ishaderdevice.h"
#include "tier0/threadtools.h"

namespace DX11
{
struct MeshUpload;
class NativeDeviceFacade;
// The API owns the mode transition and resource lifecycle during migration.
class NativeDeviceBase : public IShaderAPI
{
public:
    static NativeDeviceBase *Instance() { return s_instance; }
    virtual NativeDeviceFacade &DeviceInterface() = 0;
    void ReleaseResources( bool managed = true ) { m_resources.Release( *this, managed ); }
    void ReacquireResources() { m_resources.Acquire( *this ); }
    void HandleThreadEvent( uint32 event );
    bool IsUsingGraphics() const;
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
    void Bind( IMaterial *material ) override;
    IMesh *GetDynamicMesh( IMaterial *, int, bool, IMesh *, IMesh * ) override;
    IMesh *GetDynamicMeshEx( IMaterial *, VertexFormat_t, int, bool, IMesh *, IMesh * ) override;
    void ComputeVertexDescription( unsigned char *, VertexFormat_t, MeshDesc_t & ) const override;
    int GetCurrentDynamicVBSize() override;
    int GetMaxVerticesToRender( IMaterial *material ) override;
    int GetMaxIndicesToRender() override;
    void GetMaxToRender( IMesh *, bool, int *, int * ) override;
    void DestroyVertexBuffers( bool exitingLevel = false ) override;
    void DrawDynamicMesh( const SourceMeshDraw &, const MeshUpload &, VertexFormat_t, const Vector4D * );
    void DrawMesh( const SourceMeshDraw &draw, const MeshUpload &upload, VertexFormat_t format,
                   const MeshInstanceData_t &instance );
    StateSnapshot_t TakeSnapshot() override;
    bool IsTranslucent( StateSnapshot_t id ) const override;
    bool IsAlphaTested( StateSnapshot_t id ) const override;
    bool IsDepthWriteEnabled( StateSnapshot_t id ) const override;
    bool UsesVertexAndPixelShaders( StateSnapshot_t id ) const override;
    VertexFormat_t ComputeVertexFormat( int count, StateSnapshot_t *ids ) const override;
    VertexFormat_t ComputeVertexUsage( int count, StateSnapshot_t *ids ) const override;
    void SetVertexShaderIndex( int index = -1 ) override { RenderContext().SetVertexIndex( index ); }
    void SetPixelShaderIndex( int index = 0 ) override { RenderContext().SetPixelIndex( index ); }
    void SetVertexShaderConstant( int first, const float *data, int count = 1, bool force = false ) override;
    void SetPixelShaderConstant( int first, const float *data, int count = 1, bool force = false ) override;
    void BeginPass( StateSnapshot_t snapshot ) override;
    void RenderPass( const unsigned char *pInstanceCommandBuffer, int nPass, int nPassCount ) override;
    void ClearSnapshots() override;
    void SetFullScreenTextureHandle( int handle ) override { m_fullScreen = handle; }
    void Present();
    void HandleDeviceLost() override;
    void ChangeVideoMode( const ShaderDeviceInfo_t &mode ) override;
    void GetWindowSize( int &width, int &height ) const;
    ImageFormat GetBackBufferFormat() const { return m_format; }
    int GetCurrentAdapter() const { return m_adapter; }
    int StencilBufferBits() const { return m_format == IMAGE_FORMAT_UNKNOWN ? 0 : 8; }
    bool IsAAEnabled() const { return m_mode.m_nAASamples > 1; }
    void SelectAdapter( int adapter ) { m_adapter = adapter; }
    void ShutdownMode();
    bool ApplyMode( void *window, int adapter, const ShaderDeviceInfo_t &mode, bool managerEntry );
    void GetBackBufferDimensions( int &width, int &height ) const override;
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
    virtual bool IsInSelectionMode() const = 0;
    // Must resolve both SM5 variants, input layout, instance commands and
    // fixed-function state. A missing implementation blocks API registration.
    virtual bool PreparePass( const SourceSnapshot &snapshot, VertexFormat_t format,
                              const MeshInstanceData_t &instance, const unsigned char *commands ) = 0;
    virtual void ReleaseBuffers() = 0;
    virtual void RestoreBuffers() = 0;
    virtual bool OnDeviceInit() = 0;
    virtual void OnDeviceShutdown() = 0;
    void ResetState() { ResetRenderState( true ); }
    virtual void DiscardVertexBuffers() = 0;
    void OtherAppInitializing( bool active );
    virtual void EvictManagedResourcesInternal() = 0;
private:
    bool m_exitingLevel = false;
    IMaterial *m_material = nullptr;
    const MeshUpload *m_upload = nullptr;
    const MeshInstanceData_t *m_instance = nullptr;
    VertexFormat_t m_vertexFormat = 0;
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

// Keep the device ABI separate from ShaderApi029. A concrete API can embed
// its device facade and return that same object throughout mode replacement.
// Shader and mesh entry points remain abstract until implemented.
class NativeDeviceFacade : public IShaderDevice
{
public:
    NativeDeviceFacade( const NativeDeviceFacade & ) = delete;
    NativeDeviceFacade &operator=( const NativeDeviceFacade & ) = delete;

    NativeDeviceBase &Owner() const { return m_owner; }
    void ReleaseResources( bool managed = true ) override { m_owner.ReleaseResources( managed ); }
    void ReacquireResources() override { m_owner.ReacquireResources(); }
    void HandleThreadEvent( uint32 event ) override { m_owner.HandleThreadEvent( event ); }
    bool IsUsingGraphics() const override { return m_owner.IsUsingGraphics(); }
    void Present() override { m_owner.Present(); }
    void GetWindowSize( int &width, int &height ) const override { m_owner.GetWindowSize( width, height ); }
    ImageFormat GetBackBufferFormat() const override { return m_owner.GetBackBufferFormat(); }
    int GetCurrentAdapter() const override { return m_owner.GetCurrentAdapter(); }
    int StencilBufferBits() const override { return m_owner.StencilBufferBits(); }
    bool IsAAEnabled() const override { return m_owner.IsAAEnabled(); }
    void GetBackBufferDimensions( int &width, int &height ) const override
    {
        m_owner.GetBackBufferDimensions( width, height );
    }
    // Both non-interactive front buffer operations are Xbox-only at 491f7e1.
    void EnableNonInteractiveMode( MaterialNonInteractiveMode_t, ShaderNonInteractiveInfo_t * ) override {}
    void RefreshFrontBufferNonInteractive() override {}

protected:
    explicit NativeDeviceFacade( NativeDeviceBase &owner ) : m_owner( owner ) {}

private:
    NativeDeviceBase &m_owner;
};
}
