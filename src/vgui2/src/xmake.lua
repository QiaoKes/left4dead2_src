target("vgui2")
    set_kind("shared")
    add_defines("DLLNAME=vgui2", "DONT_PROTECT_FILEIO_FUNCTIONS", "MEMOVERRIDE_MODULE=vgui2", "_USRDLL")
    add_deps("tier0", "tier1", "tier2", "tier3", "mathlib", "vstdlib", "dmxloader", "vgui_surfacelib")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "imm32", "shlwapi",
                 "odbc32", "odbccp32", "winmm", "ws2_32", "rpcrt4")
    add_files("bitmap.cpp", "border.cpp", "scalableimageborder.cpp", "imageborder.cpp", "fileimage.cpp",
              "../../public/filesystem_helpers.cpp", "../../public/filesystem_init.cpp",
              "inputwin32.cpp", "localizedstringtable.cpp", "memorybitmap.cpp", "messagelistener.cpp",
              "scheme.cpp", "surface.cpp", "system.cpp", "../../public/unicodefilehelpers.cpp",
              "vgui.cpp", "vgui_internal.cpp", "vgui_key_translation.cpp", "vpanel.cpp",
              "vpanelwrapper.cpp", "keyrepeat.cpp")
target_end()
