target("tier3")
    set_kind("static")
    add_defines("_LIB", "LIBNAME=tier3")
    add_deps("tier0", "tier1", "tier2", "bonesetup", "choreoobjects")
    add_files("../common/debug_lib_check.cpp", "tier3.cpp", "mdlutils.cpp",
              "choreoutils.cpp", "scenetokenprocessor.cpp", "studiohdrstub.cpp")
