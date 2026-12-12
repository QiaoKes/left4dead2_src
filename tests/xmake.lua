add_requires("gtest v1.17.0", {
    system = false,
    debug = is_mode("debug"),
    configs = {main = true, gmock = false, cmake = false, runtimes = is_mode("debug") and "MDd" or "MD"}
})

target("tier0_tests")
    set_kind("binary")
    add_deps("tier0")
    add_packages("gtest")
    -- main lives in gtest_main.lib, not in a directly linked object.
    add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
    add_files("tier0_tests.cpp")
    add_tests("default")
target_end()

if has_config("sdk_checks") then
    add_requires("libjpeg-turbo 3.1.4+1", {
        system = false, debug = is_mode("debug"),
        configs = {jpeg = "6", runtimes = is_mode("debug") and "MDd" or "MD"}
    })
    target("win64_sdk_tests")
        set_kind("binary")
        add_packages("gtest", "libjpeg-turbo")
        add_defines("VERSION_SAFE_STEAM_API_INTERFACES")
        add_files("win64_sdk_tests.cpp")
        add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
        add_linkdirs("../src/lib/win64/lib")
        add_includedirs("../src/lib/win64/include")
        add_links("steam_api64", "d3dx9")
        add_syslinks("d3d9")
        add_runenvs("PATH", path.join(os.projectdir(), "src/lib/win64/bin"))
        on_load(function ()
            local sdk = path.join(os.projectdir(), "src/lib/win64")
            for _, file in ipairs({"lib/steam_api64.lib", "bin/steam_api64.dll",
                                   "lib/d3dx9.lib", "bin/D3DX9_43.dll", "include/d3dx9.h"}) do
                if not os.isfile(path.join(sdk, file)) then
                    raise("Missing " .. file .. ". Run src/lib/prepare-win64.ps1 first.")
                end
            end
        end)
        add_tests("default")
end
