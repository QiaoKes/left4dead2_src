target("shaderapidx9")
    if has_config("render_capture") then add_defines("L4D2_RENDER_CAPTURE") end
    set_kind("shared")
    add_deps("win64_redist", {inherit = false})
    add_defines("_USRDLL", "DLLNAME=shaderapidx9", "MEMOVERRIDE_MODULE=shaderapidx9")
    add_deps("tier0", "tier1", "tier2", "mathlib", "vstdlib", "bitmap", "videocfg", "bzip2")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32")
    add_defines("SHADERAPIDX9", "SHADER_DLL_EXPORT", "PROTECTED_THINGS_ENABLE", "USE_ACTUAL_DX")
    add_includedirs("..")
    add_includedirs(path.join(os.projectdir(), "src/lib/win64/include"))
    add_linkdirs(path.join(os.projectdir(), "src/lib/win64/lib"))
    add_links("d3dx9")
    add_syslinks("ws2_32", "d3d9", "d3dcompiler")
    before_build(function ()
        local sdk = path.join(os.projectdir(), "src/lib/win64")
        for _, file in ipairs({"include/d3dx9.h", "lib/d3dx9.lib", "bin/D3DX9_43.dll"}) do
            if not os.isfile(path.join(sdk, file)) then
                raise("Missing " .. file .. ". Run src/lib/prepare-win64.ps1 first.")
            end
        end
    end)
    add_files("colorformatdx8.cpp", "../../public/filesystem_helpers.cpp", "hardwareconfig.cpp",
              "meshbase.cpp", "meshdx8.cpp", "recording.cpp", "shaderapidx8.cpp",
              "shaderdevicebase.cpp", "shaderapibase.cpp", "shaderdevicedx8.cpp",
              "shadershadowdx8.cpp", "texturedx8.cpp", "transitiontable.cpp", "cvballoctracker.cpp",
              "vertexdecl.cpp", "vertexshaderdx8.cpp", "wmi.cpp")
target_end()
