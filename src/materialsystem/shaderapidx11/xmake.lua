includes("shaderbuild.lua")

target("shaderapidx11")
    add_rules("perf.symbols")
    add_rules("dx11.sm5")
    set_kind("shared")
    add_defines("_USRDLL", "DLLNAME=shaderapidx11", "MEMOVERRIDE_MODULE=shaderapidx11",
                "SHADER_DLL_EXPORT", "PROTECTED_THINGS_ENABLE")
    add_includedirs("..")
    local sdk = get_config("renderdoc_sdk")
    if sdk and sdk ~= "" then
        add_includedirs(sdk)
        add_defines("L4D2_RENDERDOC_CAPTURE")
    end
    add_deps("tier0", "tier1", "tier2", "mathlib", "vstdlib", "bitmap", "vtf")
    add_syslinks("d3d11", "dxgi", "user32")
    add_files("dx11_post.cpp", "dx11_world.cpp", "dx11_model.cpp", "dx11_unlit.cpp", "dx11_texture.cpp",
              "dx11_backend.cpp", "dx11_timing.cpp", "dx11_mesh.cpp", "dx11_shader.cpp", "shaderapidx11.cpp")
target_end()
