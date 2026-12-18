target("vguimatsurface")
    set_kind("shared")
    add_defines("BENCHMARK", "DLLNAME=vguimatsurface", "DONT_PROTECT_FILEIO_FUNCTIONS",
                "ENABLE_CHROMEHTMLWINDOW", "GAMEUI_EXPORTS", "MEMOVERRIDE_MODULE=vguimatsurface",
                "PROTECTED_THINGS_ENABLE", "VGUIMATSURFACE_DLL_EXPORT", "_USRDLL")
    add_deps("tier0", "tier1", "tier2", "tier3", "mathlib", "vstdlib", "dmxloader", "bitmap",
             "vgui_surfacelib", "vgui_controls")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32", "ws2_32", "rpcrt4", "dwrite")
    add_files("user_fonts.cpp", "clip2d.cpp", "cursor.cpp", "../public/filesystem_helpers.cpp", "fonttexturecache.cpp",
              "input.cpp", "matsystemsurface.cpp", "memorybitmap.cpp",
              "../vgui2/src/vgui_key_translation.cpp", "../public/vgui_controls/vgui_controls.cpp")
target_end()
