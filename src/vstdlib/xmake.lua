target("vstdlib")
    set_kind("shared")
    add_defines("_USRDLL", "DLLNAME=vstdlib",
                "VSTDLIB_DLL_EXPORT")
    add_deps("tier0", "tier1")
    add_syslinks("odbc32", "odbccp32", "user32", "advapi32", "shell32", "ole32")
    add_files("../common/debug_dll_check.cpp",
              "coroutine.cpp", "cvar.cpp", "jobthread.cpp", "keyvaluessystem.cpp",
              "random.cpp", "vcover.cpp", "processutils.cpp")
