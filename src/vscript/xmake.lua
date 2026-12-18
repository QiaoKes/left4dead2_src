target("vscript")
    if has_config("simulation_trace") then add_rules("client.trace") end
    set_kind("shared")
    add_defines("_USRDLL", "DLLNAME=vscript", "MEMOVERRIDE_MODULE=vscript", "VSCRIPT_DLL_EXPORT")
    add_deps("tier0", "tier1", "vstdlib", "mathlib")
    add_syslinks("ws2_32", "shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32")
    add_includedirs(".", "languages/squirrel3/include")
    add_files("vscript.cpp", "languages/squirrel3/vsquirrel3/*.cpp")
    local sq = "languages/squirrel3/"
    add_files(sq .. "squirrel/*.cpp", sq .. "sqdbg/sqrdbg.cpp", sq .. "sqdbg/sqdbgserver.cpp",
              {defines = "PROTECTED_THINGS_DISABLE"})
    for _, name in ipairs({"aux", "blob", "math", "rex", "stream", "string"}) do
        add_files(sq .. "sqstdlib/sqstd" .. name .. ".cpp", {defines = "PROTECTED_THINGS_DISABLE"})
    end

    on_load(function (target)
        target:add("includedirs", target:autogendir())
    end)
    before_build(function (target)
        local embed = import("scripts.embed_nut", {rootdir = os.projectdir()})
        embed(target, "languages/squirrel3/vsquirrel3/init.nut", "init_nut.h", "g_Script_init")
        embed(target, "languages/squirrel3/sqdbg/serialize_state.nut", "serialize_state.inl", "serialize_state_nut")
    end)
target_end()
