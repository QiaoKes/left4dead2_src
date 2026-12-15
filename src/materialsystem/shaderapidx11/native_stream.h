#pragma once
#include <cstdint>

namespace DX11
{
// Separate IVertexBuffer/IIndexBuffer locks address bytes, not mesh-relative
// indices. A cast can change stride without discarding previously bound data.
class StreamCursor
{
public:
    explicit StreamCursor( int bytes = 0 ) : m_bytes( bytes ) {}
    int Capacity( int stride ) const { return stride > 0 ? m_bytes / stride : 0; }
    int Remaining( int stride ) const { return stride > 0 ? ( m_bytes - m_end ) / stride : 0; }
    int End() const { return m_end; }
    bool Locked() const { return m_reserved != 0; }
    void Flush() { m_flush = true; }
    void Align( int stride )
    {
        if ( stride <= 0 || m_end % stride == 0 ) return;
        const int gap = stride - m_end % stride;
        m_end += gap <= m_bytes - m_end ? gap : m_bytes - m_end;
    }
    bool Begin( int count, int stride, bool dynamic, bool append )
    {
        if ( Locked() || count <= 0 || count > Capacity( stride ) ) return false;
        if ( m_flush || count > Remaining( stride ) )
        {
            if ( append ) return false;
            m_end = 0;
        }
        if ( !dynamic && !append ) m_end = 0;
        m_flush = false;
        m_reserved = count;
        m_stride = stride;
        return true;
    }
    bool Finish( int count )
    {
        if ( !Locked() || count < 0 || count > m_reserved ) return false;
        m_end += count * m_stride;
        m_reserved = 0;
        return true;
    }
private:
    int m_bytes, m_end = 0, m_stride = 0, m_reserved = 0;
    bool m_flush = false;
};

constexpr bool ValidMeshRange( int first, int count, int available )
{
    return first >= 0 && count >= 0 && count <= available && first <= available - count;
}
}
