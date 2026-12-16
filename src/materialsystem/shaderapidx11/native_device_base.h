#pragma once
#include "native_backend.h"
#include "native_commands.h"
#include "native_matrix.h"
#include "native_pipeline.h"
#include "renderparm.h"
#include <mutex>
#include <set>
#include <tuple>
#include "native_lifecycle.h"
#include "shaderapi/ishaderdevice.h"
#include "tier0/threadtools.h"

namespace DX11
{
struct MeshUpload;
struct MeshSubmission;
struct PassBindings;
class NativeDeviceFacade;
// The API owns the mode transition and resource lifecycle during migration.
class NativeDeviceBase : public IShaderAPI
{
public:
#include "native_matrix_api.inc"
#include "native_commands_api.inc"
    void ResetRenderState( bool full = true ) override;
    double CurrentTime() const override;
    void GetLightmapDimensions( int *w, int *h ) override;
    void SetDefaultState() override;
    void GetCurrentRenderTargetDimensions( int& nWidth, int& nHeight ) const override;
    void GetCurrentViewport( int& nX, int& nY, int& nWidth, int& nHeight ) const override;
    bool InEditorMode() const override;
    ITexture *GetRenderTargetEx( int nRenderTargetID ) const override;
    void SetFloatRenderingParameter(int parm_number, float value) override;
    void SetIntRenderingParameter(int parm_number, int value) override;
    void SetVectorRenderingParameter(int parm_number, Vector const &value) override;
    float GetFloatRenderingParameter(int parm_number) const override;
    int GetIntRenderingParameter(int parm_number) const override;
    Vector GetVectorRenderingParameter(int parm_number) const override;
    void GetDX9LightState( LightState_t *state ) const override;
    bool IsHWMorphingEnabled( ) const override;
    void PushDeformation( DeformationBase_t const *Deformation ) override;
    void PopDeformation( ) override;
    int GetNumActiveDeformations() const override;
    int GetPackedDeformationInformation( int nMaskOfUnderstoodDeformations, float *pConstantValuesOut, int nBufferSize, int nMaximumDeformations, int *pNumDefsOut ) const override;
    void MarkUnusedVertexFields( unsigned int nFlags, int nTexCoordCount, bool *pUnusedTexCoords ) override;
    void GetCurrentColorCorrection( ShaderColorCorrectionInfo_t* pInfo ) override;
    ITexture *GetTextureRenderingParameter(int parm_number) const override;
    void SetScreenSizeForVPOS( int pshReg = 32 ) override;
    void SetTextureFilterMode( Sampler_t sampler, TextureFilterMode_t nMode ) override;
    TessellationMode_t GetTessellationMode() const override;
    void GetSubDDimensions( int *pWidth, int *pHeight, int *pOffsetGeometry, int *pOffsetTangents ) override;
    void ClearBuffers( bool bClearColor, bool bClearDepth, bool bClearStencil, int renderTargetWidth, int renderTargetHeight ) override;
    void ClearColor3ub( unsigned char r, unsigned char g, unsigned char b ) override;
    void ClearColor4ub( unsigned char r, unsigned char g, unsigned char b, unsigned char a ) override;
    void BindVertexShader( VertexShaderHandle_t hVertexShader ) override;
    void BindGeometryShader( GeometryShaderHandle_t hGeometryShader ) override;
    void BindPixelShader( PixelShaderHandle_t hPixelShader ) override;
    void SetRasterState( const ShaderRasterState_t& state ) override;
    void TexMinFilter( ShaderTexFilterMode_t texFilterMode ) override;
    void TexMagFilter( ShaderTexFilterMode_t texFilterMode ) override;
    void TexWrap( ShaderTexCoordComponent_t coord, ShaderTexWrapMode_t wrapMode ) override;
    void CopyRenderTargetToTexture( ShaderAPITextureHandle_t textureHandle ) override;
    void SetLights( int nCount, const LightDesc_t *pDesc ) override;
    void SetLightingOrigin( Vector vLightingOrigin ) override;
    void SetLightingState( const MaterialLightingState_t& state ) override;
    void SetAmbientLightCube( Vector4D cube[6] ) override;
    void ShadeMode( ShaderShadeMode_t mode ) override;
    void CullMode( MaterialCullMode_t cullMode ) override;
    void ForceDepthFuncEquals( bool bEnable ) override;
    void OverrideDepthEnable( bool bEnable, bool bDepthEnable ) override;
    void UpdateTexture( int xOffset, int yOffset, int w, int h, ShaderAPITextureHandle_t hDstTexture, ShaderAPITextureHandle_t hSrcTexture ) override;
    void *LockTex( ShaderAPITextureHandle_t hTexture ) override;
    void UnlockTex( ShaderAPITextureHandle_t hTexture ) override;
    void TexSetPriority( int priority ) override;
    void ClearBuffersObeyStencil( bool bClearColor, bool bClearDepth ) override;
    void ReadPixels( int x, int y, int width, int height, unsigned char *data, ImageFormat dstFormat ) override;
    void ReadPixels( Rect_t *pSrcRect, Rect_t *pDstRect, unsigned char *data, ImageFormat dstFormat, int nDstStride ) override;
    void FlushHardware() override;
    void BeginFrame() override;
    void EndFrame() override;
    int SelectionMode( bool selectionMode ) override;
    void SelectionBuffer( unsigned int* pBuffer, int size ) override;
    void ClearSelectionNames( ) override;
    void LoadSelectionName( int name ) override;
    void PushSelectionName( int name ) override;
    void PopSelectionName() override;
    void EvictManagedResources() override;
    void SetAnisotropicLevel( int nAnisotropyLevel ) override;
    void SyncToken( const char *pToken ) override;
    void SetStandardVertexShaderConstants( float fOverbright ) override;
    ShaderAPIOcclusionQuery_t CreateOcclusionQueryObject( void ) override;
    void DestroyOcclusionQueryObject( ShaderAPIOcclusionQuery_t ) override;
    void BeginOcclusionQueryDrawing( ShaderAPIOcclusionQuery_t ) override;
    void EndOcclusionQueryDrawing( ShaderAPIOcclusionQuery_t ) override;
    int OcclusionQuery_GetNumPixelsRendered( ShaderAPIOcclusionQuery_t hQuery, bool bFlush = false ) override;
    void ClearVertexAndPixelShaderRefCounts() override;
    void PurgeUnusedVertexAndPixelShaders() override;
    void DXSupportLevelChanged( int nDXLevel ) override;
    void CopyRenderTargetToTextureEx( ShaderAPITextureHandle_t textureHandle, int nRenderTargetID, Rect_t *pSrcRect = nullptr, Rect_t *pDstRect = nullptr ) override;
    void CopyTextureToRenderTargetEx( int nRenderTargetID, ShaderAPITextureHandle_t textureHandle, Rect_t *pSrcRect = nullptr, Rect_t *pDstRect = nullptr ) override;
    void EnableLinearColorSpaceFrameBuffer( bool bEnable ) override;
    void SetStencilState( const ShaderStencilState_t& state ) override;
    void ClearStencilBufferRectangle(int xmin, int ymin, int xmax, int ymax, int value) override;
    void DisableAllLocalLights() override;
    int CompareSnapshots( StateSnapshot_t snapshot0, StateSnapshot_t snapshot1 ) override;
    IMesh *GetFlexMesh() override;
    bool SupportsMSAAMode( int nMSAAMode ) override;
    bool OwnGPUResources( bool bEnable ) override;
    void BeginPIXEvent( unsigned long color, const char *szName ) override;
    void EndPIXEvent() override;
    void SetPIXMarker( uint32 color, const char *szName ) override;
    void EnableAlphaToCoverage() override;
    void DisableAlphaToCoverage() override;
    void SetDisallowAccess( bool ) override;
    void EnableShaderShaderMutex( bool ) override;
    void ShaderLock() override;
    void ShaderUnlock() override;
    void SetShadowDepthBiasFactors( float fShadowSlopeScaleDepthBias, float fShadowDepthBias ) override;
    void BindVertexBuffer( int nStreamID, IVertexBuffer *pVertexBuffer, int nOffsetInBytes, int nFirstVertex, int nVertexCount, VertexFormat_t fmt, int nRepetitions = 1 ) override;
    void BindIndexBuffer( IIndexBuffer *pIndexBuffer, int nOffsetInBytes ) override;
    void Draw( MaterialPrimitiveType_t primitiveType, int nFirstIndex, int nIndexCount ) override;
    void PerformFullScreenStencilOperation( void ) override;
    void SetScissorRect( const int nLeft, const int nTop, const int nRight, const int nBottom, const bool bEnableScissor ) override;
    bool SupportsCSAAMode( int nNumSamples, int nQualityLevel ) override;
    float GammaToLinear_HardwareSpecific( float fGamma ) const override;
    float LinearToGamma_HardwareSpecific( float fLinear ) const override;
    void SetLinearToGammaConversionTextures( ShaderAPITextureHandle_t hSRGBWriteEnabledTexture, ShaderAPITextureHandle_t hIdentityTexture ) override;
    void EnableHWMorphing( bool bEnable ) override;
    void SetFlexWeights( int nFirstWeight, int nCount, const MorphWeight_t* pWeights ) override;
    void EnableBuffer2FramesAhead( bool bEnable ) override;
    void FlipCulling( bool bFlipCulling ) override;
    void SetTextureRenderingParameter(int parm_number, ITexture *pTexture) override;
    void DrawInstances( int nInstanceCount, const MeshInstanceData_t *pInstance ) override;
    void OverrideAlphaWriteEnable( bool bOverrideEnable, bool bAlphaWriteEnable ) override;
    void OverrideColorWriteEnable( bool bOverrideEnable, bool bColorWriteEnable ) override;
    void ClearBuffersObeyStencilEx( bool bClearColor, bool bClearAlpha, bool bClearDepth ) override;
    void OnPresent( void ) override;
    void UpdateGameTime( float flTime ) override;
    void DestroyAllVertexAndPixelShaders( void ) override;
    void PrintfVA( char *fmt, va_list vargs ) override;
    void Printf( char *fmt, ... ) override;
    float Knob( char *knobname, float *setvalue = nullptr ) override;
    void AddShaderComboInformation( const ShaderComboSemantics_t *pSemantics ) override;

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
    void DrawPrimitiveLists( MeshSubmission *batch, int count, const Vector4D *modulation );
    void DrawMeshBatch( const MeshSubmission *batch, int count, bool instanced );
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
    bool IsInSelectionMode() const { return m_selecting; }
    // Must resolve both SM5 variants, input layout, instance commands and
    // fixed-function state. A missing implementation blocks API registration.
    bool PreparePass( const SourceSnapshot &snapshot, VertexFormat_t format,
                      const MeshInstanceData_t &instance, const unsigned char *commands, PassBindings &bindings );
    void ReleaseBuffers();
    void RestoreBuffers();
    bool OnDeviceInit();
    void OnDeviceShutdown();
    void ResetState() { ResetRenderState( true ); }
    void DiscardVertexBuffers();
    void OtherAppInitializing( bool active );
    void EvictManagedResourcesInternal();
private:
    PipelineState &Pipeline() { return RenderContext().Pipeline(); }
    const PipelineState &Pipeline() const { return RenderContext().Pipeline(); }
    MaterialLightingState_t m_lighting{};
    Vector m_lightingOrigin{ 0, 0, 0 };
    std::array<float, MAX_FLOAT_RENDER_PARMS> m_floatParams{};
    std::array<int, MAX_INT_RENDER_PARMS> m_intParams{};
    std::array<Vector, MAX_VECTOR_RENDER_PARMS> m_vectorParams{};
    std::array<ITexture *, MAX_TEXTURE_RENDER_PARMS> m_textureParams{};
    std::vector<BoxDeformation_t> m_deformations;
    std::vector<int> m_selectionNames;
    unsigned *m_selectionBuffer = nullptr;
    int m_selectionSize = 0;
    bool m_selecting = false, m_hwMorph = false;
    void ReportFailedPass( const SourceSnapshot &snapshot, long result );
    // Snapshot IDs are reused after ClearSnapshots. Keep the total across
    // generations, but deduplicate diagnostic lines within one generation.
    size_t m_distinctFailures = 0;
    std::set<std::tuple<int,int,int,long>> m_failedPasses;
    std::set<std::tuple<int,int,int,VertexFormat_t>> m_tracedPasses;
    bool m_tracePasses = false;
    uint64_t m_frame = 0, m_draws = 0, m_failedDraws = 0, m_rejectedBatches = 0;
    int m_pixDepth = 0;
    std::string m_syncToken;
    std::map<std::string, float> m_knobs;
    std::map<std::string, ShaderComboSemantics_t> m_semantics;
    int m_gammaTable = 0, m_gammaIdentity = 0;
    float m_time = 0;
    std::recursive_mutex m_shaderMutex;
    std::atomic<bool> m_accessDisallowed{ false }, m_lockEnabled{ false };
    bool m_exitingLevel = false;
    IMaterial *m_material = nullptr;
    const MeshSubmission *m_batch = nullptr;
    int m_instanceCount = 0;
    bool m_instanced = false;
    const MeshUpload *m_upload = nullptr;
    const MeshInstanceData_t *m_instance = nullptr;
    VertexFormat_t m_vertexFormat = 0;
    inline static NativeDeviceBase *s_instance = nullptr;
    friend class NativeDeviceFacade;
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
// The public device owns no duplicate copy of the render state.
class NativeDeviceFacade : public IShaderDevice
{
public:
    NativeDeviceFacade( const NativeDeviceFacade & ) = delete;
    NativeDeviceFacade &operator=( const NativeDeviceFacade & ) = delete;

    void SpewDriverInfo() const override;
    void SetHardwareGammaRamp( float fGamma, float fGammaTVRangeMin, float fGammaTVRangeMax, float fGammaTVExponent, bool bTVEnabled ) override;
    bool AddView( void* hWnd ) override;
    void RemoveView( void* hWnd ) override;
    void SetView( void* hWnd ) override;
    IShaderBuffer* CompileShader( const char *pProgram, size_t nBufLen, const char *pShaderVersion ) override;
    VertexShaderHandle_t CreateVertexShader( IShaderBuffer* pShaderBuffer ) override;
    void DestroyVertexShader( VertexShaderHandle_t hShader ) override;
    GeometryShaderHandle_t CreateGeometryShader( IShaderBuffer* pShaderBuffer ) override;
    void DestroyGeometryShader( GeometryShaderHandle_t hShader ) override;
    PixelShaderHandle_t CreatePixelShader( IShaderBuffer* pShaderBuffer ) override;
    void DestroyPixelShader( PixelShaderHandle_t hShader ) override;
    IMesh* CreateStaticMesh( VertexFormat_t vertexFormat, const char *pTextureBudgetGroup, IMaterial * pMaterial = nullptr, VertexStreamSpec_t *pStreamSpec = nullptr ) override;
    void DestroyStaticMesh( IMesh* mesh ) override;
    IVertexBuffer *CreateVertexBuffer( ShaderBufferType_t type, VertexFormat_t fmt, int nVertexCount, const char *pBudgetGroup ) override;
    void DestroyVertexBuffer( IVertexBuffer *pVertexBuffer ) override;
    IIndexBuffer *CreateIndexBuffer( ShaderBufferType_t bufferType, MaterialIndexFormat_t fmt, int nIndexCount, const char *pBudgetGroup ) override;
    void DestroyIndexBuffer( IIndexBuffer *pIndexBuffer ) override;
    IVertexBuffer *GetDynamicVertexBuffer( int nStreamID, VertexFormat_t vertexFormat, bool bBuffered = true ) override;
    IIndexBuffer *GetDynamicIndexBuffer() override;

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

    explicit NativeDeviceFacade( NativeDeviceBase &owner ) : m_owner( owner ) {}

private:
    NativeDeviceBase &m_owner;
};
}
