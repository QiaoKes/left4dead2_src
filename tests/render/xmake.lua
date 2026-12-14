if not has_config("game") then
    return
end

target("render_tests")
    set_kind("binary")
    add_packages("gtest")
    add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
    add_deps("bitmap", "vtf", "tier0", "tier1", "tier2", "mathlib", "vstdlib")
    -- Exercise the same runtime interface discovery used by the engine.
    add_deps("materialsystem", "shaderapidx11", "shaderapidx9", "stdshader_dx9", "stdshader_dbg",
             "studiorender", "vgui2", "vguimatsurface", "gameui", {inherit = false})
    add_files("render_tests.cpp", "reprojection_tests.cpp", "particle_interpolation_tests.cpp")
    add_files("world_lighting_tests.cpp", "screen_space_tests.cpp", "model_dynamic_light_tests.cpp")
    add_files("pbr_dds_tests.cpp", "pbr_channels_tests.cpp", "pbr_pack_tests.cpp", "pbr_manifest_tests.cpp", "model_pbr_tests.cpp")
    add_syslinks("d3d11", "d3dcompiler")
    add_defines('DX11_SHADER_ROOT=L"' .. path.join(os.projectdir(), "src/materialsystem/shaderapidx11"):gsub("\\", "/") .. '"')
    add_defines('PBR_TEST_SHADER=L"' .. path.join(os.scriptdir(), "pbr_channels_test.hlsl"):gsub("\\", "/") .. '"')
    add_defines('SCREEN_TEST_SHADER=L"' .. path.join(os.scriptdir(), "screen_space_test.hlsl"):gsub("\\", "/") .. '"')
    add_defines('WORLD_LIGHT_TEST_SHADER=L"' .. path.join(os.scriptdir(), "world_lighting_test.hlsl"):gsub("\\", "/") .. '"')
    add_defines('MODEL_LIGHT_TEST_SHADER=L"' .. path.join(os.scriptdir(), "model_dynamic_light_test.hlsl"):gsub("\\", "/") .. '"')
    add_runenvs("PATH", path.join(os.projectdir(), "src/lib/win64/bin"))
    add_tests("default")
target_end()
