#pragma once

// Private ShaderFactory service. Does not change the public IShaderUtil ABI.
// Used only if an actual device removal follows a partial material release.
struct ManagedRelease
{
    static constexpr const char *Version = "MaterialManagedRelease001";
    bool ( *complete )();
};
