#include "unicode/unicode.h"

class CUnicodeWindows final : public IUnicodeWindows
{
public:
    LRESULT DefWindowProcW( HWND window, UINT message, WPARAM wParam, LPARAM lParam ) override
    {
        return ::DefWindowProcW( window, message, wParam, lParam );
    }

    HWND CreateWindowExW( DWORD exStyle, LPCWSTR className, LPCWSTR windowName, DWORD style,
        int x, int y, int width, int height, HWND parent, HMENU menu,
        HINSTANCE instance, LPVOID param ) override
    {
        return ::CreateWindowExW( exStyle, className, windowName, style,
            x, y, width, height, parent, menu, instance, param );
    }

    ATOM RegisterClassW( const WNDCLASSW *windowClass ) override
    {
        return ::RegisterClassW( windowClass );
    }

    BOOL UnregisterClassW( LPCWSTR className, HINSTANCE instance ) override
    {
        return ::UnregisterClassW( className, instance );
    }
};

EXPOSE_SINGLE_INTERFACE( CUnicodeWindows, IUnicodeWindows, VENGINE_UNICODEINTERFACE_VERSION )
