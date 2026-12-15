#include "native_backend.h"
#include "tier0/dbg.h"

namespace DX11
{
namespace
{
NativeBackend g_backend;
}

NativeBackend &Backend()
{
    return g_backend;
}

void NativeBackend::PublishDevice( int adapter, int width, int height, ImageFormat format )
{
    m_state.ready = true;
    m_state.deviceFailed = false;
    m_state.adapter = adapter;
    m_state.width = width;
    m_state.height = height;
    m_state.backBufferFormat = format;
}

void NativeBackend::PublishResize( int width, int height, ImageFormat format )
{
    if ( !m_state.ready )
    {
        Warning( "DX11: ignoring backend resize before device initialization.\n" );
        return;
    }
    m_state.width = width;
    m_state.height = height;
    m_state.backBufferFormat = format;
}

void NativeBackend::PublishFailure()
{
    m_state.deviceFailed = true;
}

void NativeBackend::ClearDevice()
{
    m_state = {};
}

void NativeBackend::AttachRenderContext( SourceRenderContext &context )
{
    Assert( !m_context || m_context == &context );
    m_context = &context;
}

void NativeBackend::DetachRenderContext( SourceRenderContext &context )
{
    Assert( m_context == &context );
    if ( m_context == &context )
        m_context = nullptr;
}
}
