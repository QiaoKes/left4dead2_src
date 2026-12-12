target("shaderlib")
    set_kind("static")
    add_defines("_LIB", "LIBNAME=shaderlib")
    add_deps("tier0", "tier1", "mathlib")
    add_defines("FAST_MATERIALVAR_ACCESS")
    add_includedirs("..")
    add_files("../../common/debug_lib_check.cpp", "baseshader.cpp", "shaderdll.cpp",
              "shaderlib_cvar.cpp")
target_end()
