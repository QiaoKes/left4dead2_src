-- 491f7e1 eye_refract_helper.cpp, eye_refract_vs20.fxc and eye_refract_ps2x.fxc.
-- PC VS30/PS30 ordinary material and additive flashlight passes.
-- No light warp or G-buffer outputs.
function main(emit)
    emit("eye_refract", true, {"eye_refract_vs30"},
         {{"DOPIXELFOG", 1, 1}, {"SKINNING"}, {"COMPRESSED_VERTS", alias=function(c) return c.SKINNING == 0 end},
          {"DYNAMIC_LIGHT"}, {"HALFLAMBERT", alias=function(c) return c.DYNAMIC_LIGHT == 0 end}},
         nil, "SOURCE_VS30")
    emit("eye_refract", false, {"eye_refract_ps30"},
         {{"RAYTRACESPHERE"}, {"SPHERETEXKILLCOMBO"}, {"NUM_LIGHTS", 4}},
         function(c) return c.SPHERETEXKILLCOMBO <= c.RAYTRACESPHERE end)

    -- eye_refract_helper.cpp leaves LightState_t empty in the projected pass.
    -- Its own bent-normal Lambert term ignores the material's HALFLAMBERT.
    emit("eye_refract", true, {"eye_refract_vs30"},
         {{"FLASHLIGHT", 1, 1}, {"DOPIXELFOG", 1, 1}, {"HALFLAMBERT", alias=true}, {"SKINNING"},
          {"COMPRESSED_VERTS", alias=function(c) return c.SKINNING == 0 end}}, nil, "SOURCE_VS30")
    emit("eye_refract", false, {"eye_refract_ps30"},
         {{"FLASHLIGHT", 1, 1}, {"FLASHLIGHTSHADOWS"},
              {"FLASHLIGHTDEPTHFILTERMODE", 2, alias=function(c) return c.FLASHLIGHTSHADOWS == 0 end},
          {"RAYTRACESPHERE"}, {"SPHERETEXKILLCOMBO"}},
         function(c) return c.SPHERETEXKILLCOMBO <= c.RAYTRACESPHERE end)
end
