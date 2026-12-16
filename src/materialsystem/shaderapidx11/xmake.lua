-- Both the DLL and the WARP tests embed the same copy shaders in their own
-- autogen directory. FXC runs only at build time, independently of DX9 VCS.
includes("native_sm5.lua")

rule("dx11.blit")
    on_load(function (target)
        target:add("includedirs", target:autogendir())
    end)
    before_build(function (target)
        import("core.project.depend")
        import("lib.detect.find_tool")
        local fxc = find_tool("fxc.exe", {envs = target:toolchain("msvc"):runenvs(), norun = true})
        if not fxc then
            raise("DX11 copy shaders require fxc.exe from the x64 Windows SDK.")
        end
        local dir = path.join(os.projectdir(), "src/materialsystem/shaderapidx11")
        local source = path.join(dir, "native_blit.hlsl")
        os.mkdir(target:autogendir())
        local function compile(entry, profile, output)
            local header = path.join(target:autogendir(), output)
            depend.on_changed(function ()
                os.vrunv(fxc.program, {"/nologo", "/WX", "/O3", "/Ges", "/T", profile,
                    "/E", entry, "/Vn", "g_" .. entry, "/Fh", header, source})
            end, {files = {source, path.join(dir, "xmake.lua"), fxc.program},
                  values = {entry, profile}, dependfile = target:dependfile(header),
                  changed = not os.isfile(header)})
        end
        compile("BlitVS", "vs_5_0", "native_blit_vs.h")
        compile("BlitPS", "ps_5_0", "native_blit_ps.h")
    end)
rule_end()

-- Keep one offline table per architecture and configuration. The production
-- DLL and render_tests link the very same module-local archive loader.
target("dx11_sm5")
    set_kind("static")
    add_deps("bzip2")
    add_syslinks("bcrypt", {public = true})
    add_rules("dx11.sm5")
    add_files("native_sm5.cpp")
target_end()

target("shaderapidx11")
    add_rules("perf.symbols")
    add_rules("client.trace")
    if has_config("render_capture") then
        add_defines("L4D2_RENDER_CAPTURE")
        local sdk = path.join(os.projectdir(), "build/tools/renderdoc/RenderDoc_1.47_64")
        if os.isfile(path.join(sdk, "renderdoc_app.h")) and os.isfile(path.join(sdk, "renderdoc.dll")) then
            add_includedirs(sdk)
            add_files("native_gpu_capture.cpp")
            add_defines('LAB_RENDERDOC_DLL=L"' .. path.join(sdk, "renderdoc.dll"):gsub("\\", "/") .. '"')
        end
    end
    add_rules("dx11.blit")
    add_deps("dx11_sm5")
    add_files("native_matrix.cpp", "native_matrix_api.cpp")
    add_files("native_commands.cpp", "native_commands_lighting.cpp", "native_commands_fog.cpp")
    add_files("native_api.cpp", "native_output.cpp", "native_pipeline.cpp", "native_input.cpp", "native_queries.cpp", "native_debug.cpp")
    add_syslinks("d3dcompiler")
    set_kind("shared")
    add_defines("_USRDLL", "DLLNAME=shaderapidx11", "MEMOVERRIDE_MODULE=shaderapidx11",
                "SHADERAPIDX11", "SHADER_DLL_EXPORT", "PROTECTED_THINGS_ENABLE")
    add_includedirs("..")
    add_deps("tier0", "tier1", "tier2", "mathlib", "vstdlib", "bitmap", "videocfg")
    add_syslinks("d3d11", "dxgi", "user32", "ole32", "oleaut32", "wbemuuid")
    add_files("native_profile.cpp", "native_support.cpp", "../shaderapidx9/hardwareconfig.cpp")
    add_files("native_factory.cpp", "native_device.cpp", "native_backend.cpp", "native_textures.cpp", "native_render_context.cpp", "dx11_timing.cpp", "../shaderapidx9/wmi.cpp")
    add_files("native_blit.cpp", "native_sync.cpp", "native_texture_api.cpp", "native_state_api.cpp", "native_shadow.cpp", "native_mesh.cpp", "native_draw.cpp", "native_dynamic_mesh.cpp", "native_static_mesh.cpp", "native_stream.cpp")
target_end()
