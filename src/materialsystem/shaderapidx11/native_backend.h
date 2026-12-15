#pragma once

#include "bitmap/imageformat.h"

namespace DX11
{
class SourceRenderContext;

// Shared ownership boundary for the native backend.
// NativeDeviceBase remains the compatibility ABI during migration.
struct NativeBackendState
{
    bool ready = false;
    bool deviceFailed = false;
    int adapter = -1;
    int width = 0;
    int height = 0;
    ImageFormat backBufferFormat = IMAGE_FORMAT_UNKNOWN;
};

class NativeBackend final
{
public:
    NativeBackend() = default;
    NativeBackend( const NativeBackend & ) = delete;
    NativeBackend &operator=( const NativeBackend & ) = delete;

    const NativeBackendState &State() const { return m_state; }
    bool Ready() const { return m_state.ready && !m_state.deviceFailed; }
    bool DeviceFailed() const { return m_state.deviceFailed; }

    void PublishDevice( int adapter, int width, int height, ImageFormat format );
    void PublishResize( int width, int height, ImageFormat format );
    void PublishFailure();
    void ClearDevice();

    void AttachRenderContext( SourceRenderContext &context );
    void DetachRenderContext( SourceRenderContext &context );
    SourceRenderContext *RenderContext() const { return m_context; }

private:
    NativeBackendState m_state;
    SourceRenderContext *m_context = nullptr;
};

NativeBackend &Backend();
}
