target("stdshader_dx9")
    add_rules("perf.symbols")
    set_kind("shared")
    add_defines("_USRDLL", "DLLNAME=stdshader_dx9", "MEMOVERRIDE_MODULE=stdshader_dx9")
    add_deps("tier0", "tier1", "vstdlib", "mathlib", "shaderlib")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32")
    add_defines("STDSHADER_DX9_DLL_EXPORT", "FAST_MATERIALVAR_ACCESS", "USE_ACTUAL_DX")
    add_includedirs("fxctmp9", "vshtmp9")
    add_includedirs(path.join(os.projectdir(), "src/lib/win64/include"))
    add_syslinks("version", "winmm")
    add_files("aftershock.cpp", "aftershock_helper.cpp", "accumbuff4sample.cpp",
              "accumbuff5sample.cpp", "basevsshader.cpp", "bik_dx90.cpp", "black.cpp", "bloom.cpp",
              "blurfilterx.cpp", "blurfiltery.cpp", "bufferclearobeystencil_dx9.cpp",
              "cable_dx9.cpp", "cloak.cpp", "cloak_blended_pass_helper.cpp", "cloak_dx9_helper.cpp",
              "colorcorrection.cpp", "debugmrttexture.cpp", "debugmorphaccumulator_dx9.cpp",
              "debugtextureview.cpp", "decalmodulate_dx9.cpp", "depthoffield_dx9.cpp",
              "depthwrite.cpp", "downsample.cpp", "downsample_nohdr.cpp", "engine_post_dx9.cpp",
              "emissive_scroll_blended_pass_helper.cpp", "eye_refract.cpp",
              "eye_refract_helper.cpp", "eyes_dx8_dx9_helper.cpp", "eyes_dx9.cpp",
              "eyeglint_dx9.cpp", "flesh_interior_blended_pass_helper.cpp", "floatcombine.cpp",
              "floatcombine_autoexpose.cpp", "floattoscreen.cpp", "floattoscreen_vanilla.cpp",
              "gamecontrols.cpp", "hdrcombineto16bit.cpp", "hdrselectrange.cpp",
              "hsl_filmgrain_pass1.cpp", "hsl_filmgrain_pass2.cpp", "filmgrain.cpp", "filmdust.cpp",
              "hsv.cpp", "icesurface_dx9.cpp", "icesurface_helper.cpp", "infected.cpp",
              "introscreenspaceeffect.cpp", "lightmappedgeneric_dx9.cpp",
              "lightmappedgeneric_dx9_helper.cpp", "lightmappedreflective.cpp", "lightshafts.cpp",
              "lightshafts_helper.cpp", "modulate_dx9.cpp", "monitorscreen_dx9.cpp",
              "morphaccumulate_dx9.cpp", "morphweight_dx9.cpp", "motion_blur_dx9.cpp",
              "occlusion_dx9.cpp", "parallaxtest.cpp", "particlelitgeneric_dx9.cpp",
              "particlelitgeneric_dx9_helper.cpp", "particlesphere_dx9.cpp", "portal.cpp",
              "portalstaticoverlay.cpp", "portal_refract.cpp", "portal_refract_helper.cpp",
              "proto_ice.cpp", "proto_ice_helper.cpp", "prototype.cpp", "prototype_helper.cpp",
              "refract.cpp", "refract_dx9_helper.cpp", "sample4x4.cpp", "sample4x4_blend.cpp",
              "screenspace_general.cpp", "sfm_blurfilterx.cpp", "sfm_blurfiltery.cpp",
              "sfm_shape.cpp", "sfm_downsample.cpp", "sfm_integercombine.cpp",
              "sfm_ambientocclusion.cpp", "sfm_ao_blur.cpp", "shadow.cpp", "shadowbuild_dx9.cpp",
              "shatteredglass.cpp", "showz.cpp", "phong_dx9_helper.cpp", "sky_hdr_dx9.cpp",
              "splinerope.cpp", "sprite_dx9.cpp", "spritecard.cpp", "teeth.cpp", "treeleaf.cpp",
              "unlitgeneric_dx9.cpp", "unlittwotexture_dx9.cpp", "vertexlitgeneric_dx9.cpp",
              "vertexlitgeneric_dx9_helper.cpp", "volume_clouds.cpp", "volume_clouds_helper.cpp",
              "vortwarp_dx9.cpp", "water.cpp", "windowimposter_dx90.cpp", "wireframe_dx9.cpp",
              "worldtwotextureblend.cpp", "worldvertextransition.cpp",
              "worldvertextransition_dx8_helper.cpp", "writez_dx9.cpp", "writestencil_dx9.cpp",
              "../shader_dll_verify.cpp")
target_end()

target("stdshader_dbg")
    set_kind("shared")
    add_defines("_USRDLL", "DLLNAME=stdshader_dbg", "MEMOVERRIDE_MODULE=stdshader_dbg")
    add_deps("tier0", "tier1", "vstdlib", "mathlib", "shaderlib")
    add_syslinks("shell32", "user32", "advapi32", "gdi32", "comdlg32", "ole32")
    add_defines("STDSHADER_DBG_DLL_EXPORT", "FAST_MATERIALVAR_ACCESS")
    add_includedirs("fxctmp9", "vshtmp9")
    add_includedirs(path.join(os.projectdir(), "src/lib/win64/include"))
    add_syslinks("version", "winmm")
    add_files("basevsshader.cpp", "debugdepth.cpp", "debugdrawenvmapmask.cpp", "debugluxel.cpp",
              "debugnormalmap.cpp", "debugtangentspace.cpp", "fillrate.cpp",
              "../shader_dll_verify.cpp")
target_end()
