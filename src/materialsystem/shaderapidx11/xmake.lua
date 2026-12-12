target("shaderapidx11")
    set_kind("shared")
    add_defines("_USRDLL", "DLLNAME=shaderapidx11", "MEMOVERRIDE_MODULE=shaderapidx11",
                "SHADER_DLL_EXPORT", "PROTECTED_THINGS_ENABLE")
    add_includedirs("..")
    add_deps("tier0", "tier1", "tier2", "mathlib", "vstdlib")
    add_syslinks("d3d11", "dxgi", "user32")
    add_files("dx11_backend.cpp", "shaderapidx11.cpp")
target_end()
