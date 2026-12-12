-- Source sets follow the WoA IVP build pinned in prepare-physics.ps1.
local root = "vendor/ivp/"
local havok = root .. "havana/havok/"
for _, name in ipairs({"hk_base", "hk_math", "havana_constraints"}) do
    local dir = name == "havana_constraints" and "hk_physics" or name
    target(name)
        set_kind("static")
        add_defines("VPHYSICS_EXPORTS", "HAVANA_CONSTRAINTS", "HAVOK_MOPP")
        add_files(havok .. dir .. "/**.cpp")
        add_includedirs(havok, havok .. dir)
        if name == "havana_constraints" then
            add_defines("IVP_VERSION_SDK")
            add_includedirs(root .. "havana", root .. "ivp_physics", root .. "ivp_controller")
        end
        if name ~= "hk_base" then
            add_includedirs(root .. "ivp_utility")
        end
    target_end()
end

target("ivp_compactbuilder")
    set_kind("static")
    add_defines("IVP_VERSION_SDK", "HAVOK_MOPP")
    add_includedirs(root .. "ivp_compact_builder", havok, root .. "ivp_physics", root .. "ivp_utility",
                    root .. "ivp_controller", root .. "ivp_surface_manager", root .. "ivp_collision")
    add_files(root .. "ivp_compact_builder/*.cxx|3dsimport_load.cxx|3dsimport_out.cxx")
target_end()

target("ivp_physics")
    set_kind("static")
    add_deps("tier0", "ivp_compactbuilder", "havana_constraints", "hk_math", "hk_base")
    add_defines("VPHYSICS_EXPORTS")
    add_defines("HAVOK_MOPP", "IVP_VERSION_SDK", "HAVANA_CONSTRAINTS", {public = true})
    add_includedirs(havok, {public = true})
    for _, dir in ipairs({"ivp_physics", "ivp_utility", "ivp_controller", "ivp_collision",
                         "ivp_surface_manager", "ivp_intern"}) do
        add_includedirs(root .. dir, {public = true})
        add_files(root .. dir .. "/*.cxx")
    end
    add_files(root .. "ivp_controller/ivp_controller_airboat.cpp")
target_end()
