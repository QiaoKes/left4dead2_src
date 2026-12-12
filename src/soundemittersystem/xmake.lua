target("soundemittersystem")
    set_kind("shared")
    add_defines("DLLNAME=soundemittersystem", "MEMOVERRIDE_MODULE=soundemittersystem",
                "PROTECTED_THINGS_ENABLE", "SOUNDEMITTERSYSTEM_EXPORTS", "TERROR", "_USRDLL")
    add_deps("tier0", "tier1", "tier2", "vstdlib", "mathlib")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "rpcrt4", "ws2_32")
    add_includedirs(".", "../game/shared")
    add_files("soundemittersystembase.cpp", "../game/shared/interval.cpp",
              "../public/soundparametersinternal.cpp")
target_end()
