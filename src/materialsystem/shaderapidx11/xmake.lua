target("shaderapidx11")
    set_kind("shared")
    add_defines("_USRDLL", "DLLNAME=shaderapidx11", "MEMOVERRIDE_MODULE=shaderapidx11",
                "SHADER_DLL_EXPORT", "PROTECTED_THINGS_ENABLE")
    add_includedirs("..")
    add_deps("tier0", "tier1", "tier2", "mathlib", "vstdlib", "bitmap", "videocfg")
    add_syslinks("d3d11", "dxgi", "user32", "ole32", "oleaut32", "wbemuuid")
    add_files("native_factory.cpp", "native_device.cpp", "native_textures.cpp", "dx11_timing.cpp", "../shaderapidx9/wmi.cpp")
target_end()
