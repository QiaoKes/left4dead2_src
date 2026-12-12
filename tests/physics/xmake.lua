local function module_tests(module)
    target(module .. "_tests")
        set_kind("binary")
        add_packages("gtest")
        add_deps("tier0", "tier1", "mathlib", "vstdlib")
        -- Exercise the same factory lookup as the engine instead of importing the DLL.
        add_deps(module, {inherit = false})
        add_files(module .. "_tests.cpp")
        add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
        add_tests("default")
    target_end()
end

module_tests("vscript")
if os.isfile(path.join(os.projectdir(), "src/ivp/vendor/ivp/LICENSE")) then
    module_tests("vphysics")
end
