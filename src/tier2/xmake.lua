target("tier2")
    set_kind("static")
    add_defines("_LIB", "LIBNAME=tier2")
    add_deps("tier0", "tier1", "mathlib")
    add_includedirs("../public/tier2")
    add_syslinks("advapi32", "user32", "ws2_32", {public = true})
    add_files("../common/debug_lib_check.cpp", "../public/map_utils.cpp",
              "../public/materialsystem/materialsystemutil.cpp",
              "beamsegdraw.cpp", "defaultfilesystem.cpp", "fileutils.cpp",
              "keybindings.cpp", "camerautils.cpp", "meshutils.cpp", "p4helpers.cpp",
              "renderutils.cpp", "riff.cpp", "soundutils.cpp", "tier2.cpp",
              "tier2_logging.cpp", "tokenreader.cpp", "util_init.cpp",
              "utlstreambuffer.cpp", "vconfig.cpp", "socketcreator.cpp", "resourceprecacher.cpp")
