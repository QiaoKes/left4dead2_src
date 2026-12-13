#pragma once

#if defined(_WIN64) && !defined(_X360)
#include <windows.h>

// Only the installation entry point exports the resolver. Tools, tests and
// the staging executable continue to use their existing Source layout.
// A positive result is an absolute DLL path, zero is a non-bundled module,
// a negative result means the bundled module path could not be represented.
namespace RuntimeHost
{
using Resolve = int (__cdecl *)(const char *, char *, int);
inline Resolve Resolver()
{
    static const auto resolve = reinterpret_cast<Resolve>(
        GetProcAddress(GetModuleHandleW(nullptr), "L4D2ResolveInstalledModule"));
    return resolve;
}
}
#endif
