target("launcher")
    add_rules("client.trace")
    set_kind("shared")
    add_rules("runtime.layout")
    add_defines("DLLNAME=launcher", "LAUNCHERONLY", "MEMOVERRIDE_MODULE=launcher", "_USRDLL", "BINK_VIDEO",
                "VERSION_SAFE_STEAM_API_INTERFACES")
    add_deps("tier0", "tier1", "tier2", "tier3", "vstdlib", "appframework")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "shlwapi", "winmm",
                 "wsock32", "odbc32", "odbccp32", "dinput8", "ddraw", "ws2_32", "rpcrt4")
    add_linkdirs("../lib/win64/lib")
    add_links("steam_api64")
    add_files("../public/filesystem_init.cpp", "launcher.cpp", "reslistgenerator.cpp")
target_end()
