if not has_config("game") then
    return
end

target("render_tests")
    add_rules("dx11.blit", "dx11.sm5")
    add_files("native_matrix_tests.cpp", "../../src/materialsystem/shaderapidx11/native_matrix.cpp")
    add_files("native_commands_tests.cpp", "native_sm5_tests.cpp", "../../src/materialsystem/shaderapidx11/native_sm5.cpp")
    add_files("native_unlit_tests.cpp", "../../src/materialsystem/shaderapidx11/native_input.cpp")
    add_syslinks("d3dcompiler")
    set_kind("binary")
    add_packages("gtest")
    add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
    add_deps("bitmap", "vtf", "tier0", "tier1", "tier2", "mathlib", "vstdlib")
    -- Exercise the same runtime interface discovery used by the engine.
    add_deps("materialsystem", "shaderapidx11", "shaderapidx9", "stdshader_dx9", "stdshader_dbg",
             "studiorender", "vgui2", "vguimatsurface", "gameui", {inherit = false})
    add_files("render_tests.cpp", "particle_interpolation_tests.cpp", "model_dynamic_light_tests.cpp")
    -- Use the production store with a private WARP device, without a test DLL export.
    add_files("native_texture_tests.cpp", "../../src/materialsystem/shaderapidx11/native_textures.cpp")
    add_files("../../src/materialsystem/shaderapidx11/native_blit.cpp", "../../src/materialsystem/shaderapidx11/native_sync.cpp")
    add_files("native_static_mesh_tests.cpp", "native_mesh_tests.cpp", "../../src/materialsystem/shaderapidx11/native_mesh.cpp")
    add_files("native_render_context_tests.cpp", "../../src/materialsystem/shaderapidx11/native_render_context.cpp")
    add_includedirs("../../src/materialsystem")
    add_files("native_lifecycle_tests.cpp")
    add_files("native_profile_tests.cpp", "../../src/materialsystem/shaderapidx11/native_profile.cpp",
              "../../src/materialsystem/shaderapidx11/native_support.cpp")
    add_syslinks("d3d11")
    add_runenvs("PATH", path.join(os.projectdir(), "src/lib/win64/bin"))
    add_tests("default")
target_end()
