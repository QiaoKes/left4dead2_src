target("bitmap")
    set_kind("static")
    add_defines("_LIB", "LIBNAME=bitmap")
    add_deps("tier0", "tier1", "tier2", "mathlib")
    add_defines("L4D2_BITMAP_PORTABLE_COMPRESSION=1")
    add_includedirs(path.join(os.projectdir(), "src/lib/win64/include"))
    add_files("../common/debug_lib_check.cpp", "imagebyteswap.cpp", "colorconversion.cpp",
              "float_bm.cpp", "float_bm2.cpp", "float_bm3.cpp", "float_bm_bilateral_filter.cpp",
              "float_cube.cpp", "imageformat.cpp", "psd.cpp", "psheet.cpp", "resample.cpp",
              "tgaloader.cpp", "tgawriter.cpp", "float_bm4.cpp")
target_end()
