target("responselib")
    set_kind("static")
    add_defines("LIBNAME=responselib", "_LIB")
    add_deps("tier0", "tier1")
    add_files("responselib.cpp", "responsedb.cpp", "responsequery.cpp", "rule.cpp", "test_funcs.cpp",
              "../common/debug_lib_check.cpp")
target_end()
