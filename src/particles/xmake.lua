target("particles")
    set_kind("static")
    add_defines("LIBNAME=particles", "_LIB")
    add_deps("tier0", "tier1", "tier2", "mathlib", "dmxloader")
    add_files("builtin_constraints.cpp", "builtin_initializers.cpp", "builtin_particle_emitters.cpp",
              "builtin_particle_forces.cpp", "addbuiltin_ops.cpp", "builtin_particle_ops.cpp",
              "builtin_particle_render_ops.cpp", "particle_sort.cpp", "particles.cpp",
              "../common/debug_lib_check.cpp")
target_end()
