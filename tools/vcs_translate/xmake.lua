set_project("vcs_translate")
set_allowedplats("windows")
set_allowedarchs("windows|x64")
set_defaultarchs("windows|x64")
set_toolchains("msvc")
set_targetdir("$(projectdir)")
set_optimize("fastest")
set_exceptions("cxx")
add_cxxflags("/std:c++23", {force = true})
add_defines("NOMINMAX", "_CRT_SECURE_NO_WARNINGS")

target("vcs_translate")
    set_kind("binary")
    add_files("translate.cpp")
    add_includedirs("$(projectdir)/mojoshader")
    add_files("$(projectdir)/mojoshader/mojoshader.c",
              "$(projectdir)/mojoshader/mojoshader_common.c",
              "$(projectdir)/mojoshader/profiles/mojoshader_profile_common.c",
              "$(projectdir)/mojoshader/profiles/mojoshader_profile_hlsl.c")
    add_defines("MOJOSHADER_NO_VERSION_INCLUDE")
    for _, profile in ipairs({"D3D", "BYTECODE", "GLSL", "GLSL120", "GLSLES",
                              "GLSLES3", "ARB1", "ARB1_NV", "METAL", "SPIRV", "GLSPIRV"}) do
        add_defines("SUPPORT_PROFILE_" .. profile .. "=0")
    end
    add_syslinks("d3d11", "d3dcompiler")
target_end()

target("vcs_draw")
    set_kind("binary")
    add_files("draw.cpp")
    add_syslinks("d3d11", "d3dcompiler", "d3d9", "user32")
target_end()

target("vcs_link")
    set_kind("binary")
    add_files("link.cpp")
    add_syslinks("d3dcompiler")
target_end()
