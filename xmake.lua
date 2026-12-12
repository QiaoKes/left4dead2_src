set_project("left4dead2_src")
set_allowedplats("windows")
set_allowedarchs("windows|x64")
set_defaultarchs("windows|x64")
add_rules("mode.debug", "mode.release")
set_toolchains("msvc")
set_runtimes(is_mode("debug") and "MDd" or "MD")

-- Require the final C++23 mode even when Xmake maps c++23 to a preview flag.
add_cxxflags("/std:c++23", {force = true})
add_includedirs("src/common", "src/public", "src/public/tier0", "src/public/tier1")
add_defines("WIN32", "WIN64", "_WINDOWS", "PLATFORM_64BITS=1", "X64BITS",
            "COMPILER_MSVC=1", "COMPILER_MSVC64=1", "MSVC=1", "NO_X360_XDK",
            "_DLL_EXT=.dll", "_CRT_SECURE_NO_WARNINGS", "_CRT_NONSTDC_NO_DEPRECATE",
            "RAD_TELEMETRY_DISABLED", "DISABLE_ETW")
if is_mode("debug") then
    add_defines("_DEBUG", "DEBUG")
else
    add_defines("NDEBUG")
end

includes("src/tier0")

option("tests")
    set_default(false)
    set_showmenu(true)
    set_description("Build GoogleTest suites")
option_end()

option("sdk_checks")
    set_default(false)
    set_showmenu(true)
    set_description("Test optional Windows x64 SDK dependencies (requires --tests=y)")
option_end()

if has_config("tests") then
    includes("tests")
end
