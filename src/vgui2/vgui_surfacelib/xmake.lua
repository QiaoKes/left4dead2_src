target("vgui_surfacelib")
    set_kind("static")
    add_defines("LIBNAME=vgui_surfacelib", "_LIB")
    add_files("bitmapfont.cpp", "fontamalgam.cpp", "fontmanager.cpp", "fonteffects.cpp",
              "texturedictionary.cpp", "win32font.cpp", "../../common/debug_lib_check.cpp")
target_end()
