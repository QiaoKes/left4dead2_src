target("bonesetup")
    set_kind("static")
    add_deps("tier0", "tier1", "mathlib")
    add_files("bone_setup.cpp", "bone_ik.cpp", "bone_utils.cpp", "bone_decode.cpp")
