set_project("L4D2-Reborn")
set_allowedplats("windows")
set_allowedarchs("windows|x64")
set_defaultarchs("windows|x64")
add_rules("mode.debug", "mode.release")
set_toolchains("msvc")
if os.getenv("L4D2_CI_CCACHE") == "1" then
    set_policy("build.ccache", true)
end
set_runtimes(is_mode("debug") and "MDd" or "MD")

option("release_ltcg")
    set_default(true)
    set_showmenu(true)
    set_description("Enable MSVC Release optimizations with /Ob3, /Gw and link-time code generation")
option_end()

option("dev_incremental")
    set_default(false)
    set_description("Use incremental MSVC linking for local gameplay iteration")
option_end()

if is_mode("release") and has_config("dev_incremental") then
    add_shflags("/INCREMENTAL", "/OPT:NOREF", "/OPT:NOICF", {force = true})
    add_ldflags("/INCREMENTAL", "/OPT:NOREF", "/OPT:NOICF", {force = true})
elseif is_mode("release") and has_config("release_ltcg") then
    add_cxflags("/Ob3", "/GL", "/Gw", "/fp:precise", {force = true})
    add_arflags("/LTCG", {force = true})
    add_shflags("/LTCG", "/INCREMENTAL:NO", "/OPT:REF", "/OPT:ICF", {force = true})
    add_ldflags("/LTCG", "/INCREMENTAL:NO", "/OPT:REF", "/OPT:ICF", {force = true})
end

-- Require the final C++23 mode even when Xmake maps c++23 to a preview flag.
add_cxxflags("/std:c++23", {force = true})
-- Legacy Source headers depend on MSVC extensions and mutable string arguments.
add_cxxflags("/permissive", "/Zc:strictStrings-", "/bigobj", {force = true})
add_includedirs("src/common", "src/public", "src/public/tier0", "src/public/tier1")
add_defines("WIN32", "WIN64", "_WINDOWS", "PLATFORM_64BITS=1", "X64BITS",
            "COMPILER_MSVC=1", "COMPILER_MSVC64=1", "MSVC=1", "NO_X360_XDK",
            "_DLL_EXT=.dll", "_CRT_SECURE_NO_WARNINGS", "_CRT_NONSTDC_NO_DEPRECATE",
            "RAD_TELEMETRY_DISABLED", "NTELEMETRY=1", "DISABLE_ETW")
if is_mode("debug") then
    add_defines("_DEBUG", "DEBUG")
else
    add_defines("NDEBUG")
end

option("game")
    set_default(true)
    set_showmenu(true)
    set_description("Build the Windows x64 client with DX11 and the DX9 reference backend")
option_end()

option("render_capture")
    set_default(false)
    set_showmenu(true)
    set_description("Build isolated dual-backend diagnostics (not for distribution)")
option_end()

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

option("perf_background")
    set_default(false)
    set_showmenu(true)
    set_description("Enable the isolated performance-build -perfbackground focus hook")
option_end()

option("bone_probe")
    set_default(false)
    set_showmenu(true)
    set_description("Enable isolated client bone diagnostics")
option_end()

option("simulation_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Include local server simulation in the isolated Tracy build")
option_end()

option("client_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Tracy 0.12.2 zones for isolated client diagnostics")
option_end()

if has_config("client_trace") then
    target("client_tracy")
        set_kind("shared")
        add_files("build/tools/tracy-0.12.2/public/TracyClient.cpp", "src/tier0/replay_trace.cpp")
        add_defines("L4D2_REPLAY_TRACE")
        add_defines("TRACY_ENABLE", "TRACY_EXPORTS", "TRACY_ON_DEMAND", "TRACY_ONLY_LOCALHOST",
                    "TRACY_MANUAL_LIFETIME", "TRACY_DELAYED_INIT",
                    "TRACY_NO_BROADCAST", "TRACY_NO_SYSTEM_TRACING", "TRACY_NO_SAMPLING", "TRACY_NO_CALLSTACK")
        add_syslinks("ws2_32", "dbghelp", "advapi32", "user32")
    target_end()
end

rule("client.trace")
    on_load(function (target)
        if not has_config("client_trace") then return end
        target:add("deps", "client_tracy")
        if target:name() == "materialsystem" then target:add("defines", "L4D2_REPLAY_TRACE") end
        local files = {["launcher.cpp"]=true, ["host.cpp"]=true, ["cmaterialsystem.cpp"]=true, ["native_device.cpp"]=true,
                       ["studiorender.cpp"]=true, ["native_draw.cpp"]=true,
                       ["cdll_client_int.cpp"]=true, ["clientleafsystem.cpp"]=true,
                       ["c_baseanimating.cpp"]=true, ["modelrendersystem.cpp"]=true, ["viewrender.cpp"]=true, ["soundemittersystem.cpp"]=true}
        if has_config("simulation_trace") then
            for _, name in ipairs({"sv_main.cpp","sv_packedentities.cpp","vsquirrel3.cpp","gameinterface.cpp","physics.cpp","nextbotpathfollow.cpp","nextbot.cpp","infected.cpp","zombiebotlocomotion.cpp","zombiebotbody.cpp","zombiebotvision.cpp"}) do files[name] = true end
        end
        for _, file in ipairs(target:sourcefiles()) do
            if files[path.filename(file)] then
                target:fileconfig_add(file, {defines={"L4D2_CLIENT_TRACE", "TRACY_ENABLE", "TRACY_IMPORTS", "TRACY_ON_DEMAND",
                                                     "TRACY_MANUAL_LIFETIME", "TRACY_DELAYED_INIT", "L4D2_REPLAY_TRACE"},
                    includedirs={path.join(os.projectdir(), "build/tools/tracy-0.12.2/public")}})
            end
        end
    end)
rule_end()

option("perf_symbols")
    set_default(false)
    set_showmenu(true)
    set_description("Emit matching PDBs for optimized gameplay and rendering DLLs")
option_end()

rule("perf.symbols")
    on_load(function (target)
        if is_mode("release") and has_config("perf_symbols") then
            target:add("cxflags", "/Z7", {force = true})
            target:add("shflags", "/DEBUG:FULL", "/INCREMENTAL:NO", "/OPT:REF", "/OPT:ICF", {force = true})
        end
    end)
rule_end()

if has_config("game") or (has_config("tests") and has_config("sdk_checks")) then
    add_requires("libjpeg-turbo 3.1.4+1", {
        system = false, debug = is_mode("debug"),
        configs = {jpeg = "6", runtimes = is_mode("debug") and "MDd" or "MD"}
    })
end

includes("src/tier0", "src/tier1", "src/vstdlib", "src/mathlib", "src/tier2", "src/tier3")
includes("src/utils/bzip2", "src/bonesetup", "src/choreoobjects")
includes("src/socketlib", "src/vpklib", "src/dmxloader", "src/responselib", "src/raytrace")
includes("src/particles", "src/particles_server", "src/appframework", "src/filesystem")
includes("src/scenefilecache", "src/soundemittersystem", "src/datacache", "src/vscript")
if os.isfile("src/ivp/vendor/ivp/LICENSE") then
    includes("src/ivp", "src/vphysics")
end
if has_config("game") then
    includes("src/bitmap", "src/vtf", "src/videocfg", "src/materialsystem", "src/studiorender")
    includes("src/vgui2/src", "src/vgui2/vgui_surfacelib", "src/vgui2/vgui_controls", "src/vgui2/matsys_controls")
    includes("src/vguimatsurface", "src/inputsystem", "src/soundsystem", "src/gameui", "src/serverbrowser")
    includes("src/launcher", "src/launcher_main", "src/unicode", "src/engine", "src/matchmaking")
    includes("src/gcsdk", "src/engine/voice_codecs/minimp3", "src/game/client", "src/game/server")
    includes("src/engine/voice_codecs/speex", "src/valve_avi")
    includes("scripts/runtime.lua")
end

if has_config("tests") then
    includes("tests")
end
