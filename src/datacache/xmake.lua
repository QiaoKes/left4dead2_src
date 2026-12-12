target("datacache")
    set_kind("shared")
    add_defines("DLLNAME=datacache", "MDLCACHE_DLL_EXPORT", "MEMOVERRIDE_MODULE=datacache", "_USRDLL")
    add_deps("tier0", "tier1", "tier2", "tier3", "vstdlib", "mathlib")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "ws2_32", "rpcrt4")
    add_files("datacache.cpp", "mdlcache.cpp", "resourceaccesscontrol.cpp", "precachesystem.cpp",
              "../public/studio.cpp", "../public/studio_virtualmodel.cpp",
              "../common/studiobyteswap.cpp", "../utils/common/datalinker.cpp")
target_end()
