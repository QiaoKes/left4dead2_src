target("choreoobjects")
    set_kind("static")
    add_deps("tier0", "tier1", "mathlib")
    add_includedirs("../game/shared", "../utils/common")
    add_files("../game/shared/choreoactor.cpp", "../game/shared/choreochannel.cpp",
              "../game/shared/choreoevent.cpp", "../game/shared/choreoscene.cpp",
              "../game/shared/sceneimage.cpp")
