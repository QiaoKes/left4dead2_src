target("mathlib")
    add_rules("perf.symbols")
    set_kind("static")
    add_defines("_LIB", "LIBNAME=mathlib", "MATHLIB_LIB=1")
    add_includedirs("../public/mathlib")
    add_deps("tier0")
    add_files("../common/debug_lib_check.cpp",
              "almostequal.cpp", "anorms.cpp", "box_buoyancy.cpp", "bumpvects.cpp",
              "cholesky.cpp", "color_conversion.cpp", "eigen.cpp", "expressioncalculator.cpp",
              "fasttrig.cpp", "halton.cpp", "icekey.cpp", "imagequant.cpp", "lightdesc.cpp",
              "mathlib_base.cpp", "planefit.cpp", "polygon.cpp", "polyhedron.cpp",
              "powsse.cpp", "quantize.cpp", "randsse.cpp", "simdvectormatrix.cpp",
              "simplex.cpp", "sparse_convolution_noise.cpp", "spherical.cpp",
              "sseconst.cpp", "ssenoise.cpp", "vmatrix.cpp")
