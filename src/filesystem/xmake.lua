target("filesystem_stdio")
    set_kind("shared")
    add_defines("DLLNAME=filesystem_stdio", "DONT_PROTECT_FILEIO_FUNCTIONS", "FILESYSTEM_STDIO_EXPORTS",
                "MEMOVERRIDE_MODULE=filesystem_stdio", "PROTECTED_THINGS_ENABLE", "_USRDLL")
    add_deps("tier0", "tier1", "tier2", "vstdlib", "vpklib")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "rpcrt4", "ws2_32")
    add_files("basefilesystem.cpp", "filetracker.cpp", "filesystem_async.cpp", "filesystem_stdio.cpp",
              "../public/kevvaluescompiler.cpp", "../public/zip_utils.cpp", "queuedloader.cpp")
target_end()
