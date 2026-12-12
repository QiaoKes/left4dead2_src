target("scenefilecache")
    set_kind("shared")
    add_defines("DLLNAME=scenefilecache", "MEMOVERRIDE_MODULE=scenefilecache", "PROTECTED_THINGS_ENABLE",
                "_USRDLL")
    add_deps("tier0", "tier1", "vstdlib")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "rpcrt4")
    add_includedirs(".", "../game/shared")
    add_files("scenefilecache.cpp")
target_end()
