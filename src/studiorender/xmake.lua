target("studiorender")
    add_rules("perf.symbols")
    add_rules("client.trace")
    set_kind("shared")
    if has_config("tests") then
        add_defines("STUDIO_DECAL_TESTS")
    end
    add_defines("_USRDLL", "DLLNAME=studiorender", "MEMOVERRIDE_MODULE=studiorender")
    add_deps("tier0", "tier1", "tier2", "mathlib", "vstdlib", "bitmap", "tier3")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32")
    add_defines("STUDIORENDER_EXPORTS", "PROTECTED_THINGS_ENABLE")
    add_files("studiorender.cpp", "studiorendercontext.cpp", "flexrenderdata.cpp", "r_studio.cpp",
              "r_studiodecal.cpp", "r_studiodraw.cpp", "r_studiodraw_computeflexedvertex.cpp",
              "r_studioflex.cpp", "r_studiosubd.cpp", "r_studiosubd_patches.cpp",
              "r_studiogettriangles.cpp", "r_studiolight.cpp")
target_end()
