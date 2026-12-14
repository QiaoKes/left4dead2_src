if not has_config("game") then return end

target("renderlab_warp")
    set_kind("binary")
    add_files("warp.cpp", "effects.cpp", "passes.cpp")
    add_includedirs("../render")
    -- Only the isolated test executable can opt in at run time. Neither the
    -- client nor the Lab links against RenderDoc or redistributes its DLL.
    local capture = path.join(os.projectdir(), "build/tools/renderdoc/RenderDoc_1.47_64")
    if os.isfile(path.join(capture, "renderdoc_app.h")) and os.isfile(path.join(capture, "renderdoc.dll")) then
        add_includedirs(capture)
        add_defines('LAB_RENDERDOC_DLL=L"' .. path.join(capture, "renderdoc.dll"):gsub("\\", "/") .. '"')
    end
    add_syslinks("d3d11", "d3dcompiler")
    add_defines('DX11_SHADER_ROOT=L"' .. path.join(os.projectdir(), "src/materialsystem/shaderapidx11"):gsub("\\", "/") .. '"')
    add_defines('RENDERLAB_SHADER_PATH=L"' .. path.join(os.scriptdir(), "lab.hlsl"):gsub("\\", "/") .. '"')
    add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
target_end()
