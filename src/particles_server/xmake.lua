target("particles_server")
    set_kind("static")
    add_defines("LIBNAME=particles_server", "SERVER_PARTICLE_LIB=1", "_LIB")
    add_deps("tier0", "tier1", "tier2", "mathlib", "dmxloader")
    add_files("../particles/builtin_constraints.cpp", "../particles/builtin_initializers.cpp",
              "../particles/builtin_particle_emitters.cpp", "../particles/builtin_particle_forces.cpp",
              "../particles/addbuiltin_ops.cpp", "../particles/builtin_particle_ops.cpp",
              "../particles/builtin_particle_render_ops.cpp", "../particles/particle_sort.cpp",
              "../particles/particles.cpp", "../common/debug_lib_check.cpp")
target_end()
