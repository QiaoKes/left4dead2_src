includes("shaderlib", "stdshaders", "shaderapidx9", "shaderapidx11")

target("materialsystem")
    add_rules("client.trace")
    add_rules("perf.symbols")
    set_kind("shared")
    add_defines("_USRDLL", "DLLNAME=materialsystem", "MEMOVERRIDE_MODULE=materialsystem")
    add_deps("tier0", "tier1", "tier2", "mathlib", "vstdlib", "bitmap", "shaderlib", "vtf")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32")
    add_defines("DEFINE_MATERIALSYSTEM_INTERFACE", "MATERIALSYSTEM_EXPORTS", "PROTECTED_THINGS_ENABLE")
    add_files("ccolorcorrection.cpp", "cmaterial.cpp", "cmaterial_queuefriendly.cpp",
              "cmaterialsubrect.cpp", "cmaterialvar.cpp", "cmatnullrendercontext.cpp",
              "colorspace.cpp", "ctexture.cpp", "../public/filesystem_helpers.cpp",
              "imagepacker.cpp", "mat_stub.cpp", "materialsystem_global.cpp", "morph.cpp",
              "subdmgr.cpp", "occlusionquerymgr.cpp", "shadersystem.cpp", "texturemanager.cpp",
              "pch_materialsystem.cpp", "cmaterialdict.cpp", "cmaterialsystem.cpp",
              "cmatlightmaps.cpp", "cmatrendercontext.cpp", "cmatqueuedrendercontext.cpp")
target_end()
