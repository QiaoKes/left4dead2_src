target("dmxloader")
    set_kind("static")
    add_defines("DMXLOADER_LIB", "LIBNAME=dmxloader", "_LIB")
    add_deps("tier0", "tier1")
    add_files("dmxattribute.cpp", "dmxelement.cpp", "dmxloader.cpp", "dmxloadertext.cpp",
              "dmxserializationdictionary.cpp", "../common/debug_lib_check.cpp")
target_end()
