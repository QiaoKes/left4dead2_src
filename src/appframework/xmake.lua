target("appframework")
    set_kind("static")
    add_defines("LIBNAME=appframework", "_LIB")
    add_deps("tier0", "tier1", "tier2", "tier3", "vstdlib", "mathlib")
    add_files("appsystemgroup.cpp", "../public/filesystem_init.cpp", "vguimatsysapp.cpp", "winapp.cpp",
              "../common/debug_lib_check.cpp")
target_end()
