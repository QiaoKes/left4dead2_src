#pragma once
#include "runtime_paths.h"
#include <windows.h>

namespace RuntimePaths
{
inline std::optional<fs::path> ExecutableRoot()
{
    wchar_t exe[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return RootFromExecutable(std::wstring_view(exe, length), MAX_PATH);
}

// The legacy Source path interfaces still use the process ANSI code page.
// Fail instead of redirecting reads or writes to a substituted filename.
inline bool CopySourcePath(const fs::path& path, char* out, int capacity)
{
    if (!out || capacity <= 0)
        return false;
    out[0] = 0;
    const UINT page = GetACP();
    const bool unicode = page == CP_UTF8 || page == 54936; // GB18030
    BOOL replaced = FALSE;
    if (path.empty() || !WideCharToMultiByte(page, unicode ? WC_ERR_INVALID_CHARS : WC_NO_BEST_FIT_CHARS,
            path.c_str(), -1, out, capacity, nullptr, unicode ? nullptr : &replaced) || replaced)
    {
        out[0] = 0;
        return false;
    }
    return true;
}
} // namespace RuntimePaths
