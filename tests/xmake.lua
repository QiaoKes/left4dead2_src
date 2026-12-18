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

if has_config("client_trace") then
    target("tracy_probe")
        set_kind("binary")
        set_default(false)
        add_deps("tier0", "client_tracy")
        add_packages("gtest")
        add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
        add_defines("L4D2_CLIENT_TRACE", "TRACY_ENABLE", "TRACY_IMPORTS", "TRACY_ON_DEMAND",
                    "TRACY_MANUAL_LIFETIME", "TRACY_DELAYED_INIT")
        add_includedirs("../build/tools/tracy-0.12.2/public")
        add_files("performance/tracy_probe.cpp")
    target_end()
end

includes("foundation", "physics", "resources")
if has_config("game") then
    includes("render", "runtime", "renderlab")
end

if has_config("sdk_checks") then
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

target("inputsystem_tests")
    set_kind("binary")
    add_packages("gtest")
    add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
    add_files("inputsystem_tests.cpp")
    add_tests("default")
target_end()
