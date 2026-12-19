if not has_config("game") then
    return
end

rule("dx11.shadow_probe")
    before_build(function (target)
        import("core.project.depend")
        import("lib.detect.find_tool")
        local fxc = find_tool("fxc.exe", {envs = target:toolchain("msvc"):runenvs(), norun = true})
        if not fxc then raise("Shadow probe requires Windows SDK fxc.exe.") end
        local tests = path.join(os.projectdir(), "tests/render")
        local source = path.join(tests, "native_shadow_pixel.hlsl")
        local shadow = path.join(os.projectdir(), "src/materialsystem/shaderapidx11/sm5/flash_shadow.hlsli")
        os.mkdir(target:autogendir())
        for mode = -1, 2 do
            local vertex = mode < 0
            local entry = vertex and "ShadowVS" or "ShadowPS"
            local symbol = vertex and entry or entry .. tostring(mode)
            local header = path.join(target:autogendir(), symbol .. ".h")
            local args = {"/nologo", "/WX", "/O3", "/Ges", "/T", vertex and "vs_5_0" or "ps_5_0",
                          "/E", entry, "/Vn", "g_" .. symbol, "/Fh", header}
            if not vertex then
                table.insert(args, "/D")
                table.insert(args, "FLASHLIGHTDEPTHFILTERMODE=" .. tostring(mode))
            end
            table.insert(args, source)
            depend.on_changed(function () os.vrunv(fxc.program, args) end,
                {files = {source, shadow, path.join(tests, "xmake.lua"), fxc.program},
                 values = args, dependfile = target:dependfile(header), changed = not os.isfile(header)})
        end
    end)
rule_end()

target("render_tests")
    add_rules("dx11.blit", "dx11.shadow_probe")
    add_files("native_shadow_pixel_tests.cpp")
    add_files("weapon_pose_event_tests.cpp", "weapon_view_fov_tests.cpp", "weapon_hand_tests.cpp")
    add_files("material_queue_tests.cpp")
    add_files("config_sync_tests.cpp")
    add_files("optional_texture_tests.cpp", "minimap_tests.cpp", "combat_hud_tests.cpp", "combat_totals_tests.cpp", "weapon_pose_tests.cpp")
    add_deps("dx11_sm5")
    add_files("native_gpu_timing_tests.cpp")
    add_files("native_matrix_tests.cpp", "../../src/materialsystem/shaderapidx11/native_matrix.cpp")
    add_files("native_commands_tests.cpp", "native_sm5_tests.cpp")
    add_files("native_unlit_tests.cpp", "../../src/materialsystem/shaderapidx11/native_input.cpp")
    add_files("native_input_replay_tests.cpp")
    add_files("static_prop_cache_tests.cpp")
    add_files("native_infected_tests.cpp")
    add_files("native_infected_sequence_tests.cpp")
    add_syslinks("d3dcompiler", "d3d9", "user32")
    set_kind("binary")
    add_packages("gtest")
    add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
    add_deps("bitmap", "vtf", "tier0", "tier1", "tier2", "mathlib", "vstdlib")
    -- Exercise the same runtime interface discovery used by the engine.
    add_deps("materialsystem", "shaderapidx11", "shaderapidx9", "stdshader_dx9", "stdshader_dbg",
             "studiorender", "vgui2", "vguimatsurface", "gameui", {inherit = false})
    add_files("render_tests.cpp", "particle_interpolation_tests.cpp", "model_dynamic_light_tests.cpp")
    -- Use the production store with a private WARP device, without a test DLL export.
    add_files("native_msaa_tests.cpp")
    add_files("native_texture_tests.cpp", "../../src/materialsystem/shaderapidx11/native_textures.cpp")
    add_files("../../src/materialsystem/shaderapidx11/native_blit.cpp", "../../src/materialsystem/shaderapidx11/native_sync.cpp")
    add_files("native_static_mesh_tests.cpp", "native_mesh_tests.cpp", "../../src/materialsystem/shaderapidx11/native_mesh.cpp")
    add_files("native_render_context_tests.cpp", "../../src/materialsystem/shaderapidx11/native_render_context.cpp")
    add_includedirs("../../src/materialsystem")
    add_files("native_lifecycle_tests.cpp")
    add_files("native_profile_tests.cpp", "../../src/materialsystem/shaderapidx11/native_profile.cpp",
              "../../src/materialsystem/shaderapidx11/native_support.cpp")
    add_syslinks("d3d11", "gdi32", "user32")
    add_deps("vgui_surfacelib")
    add_files("font_glyph_tests.cpp")
    add_files("flyout_layout_tests.cpp")
    add_runenvs("PATH", path.join(os.projectdir(), "src/lib/win64/bin"))
    add_tests("default")
target_end()
