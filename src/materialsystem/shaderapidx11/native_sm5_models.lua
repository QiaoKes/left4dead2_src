-- 491f7e1 infected.cpp and phong_dx9_helper.cpp. Names and combo keys
-- are the original PC programs. Unlisted dimensions stay zero.
function main(emit)
    local infected = "model_infected"
    local phong = "model_phong"
    local generic = "vertexlit_and_unlit_generic"
    -- PC material helper selects local-space detail projection in both
    -- the ordinary and projected-light passes. The latter disables lighting.
    emit(generic, true, {generic .. "_vs30"},
         {{"SEAMLESS_DETAIL", 1, 1}, {"DOPIXELFOG"}, {"COMPRESSED_VERTS", 1, 1},
          {"FLASHLIGHT"}, {"DYNAMIC_LIGHT"}, {"STATICLIGHT"}, {"SKINNING"}},
         function(c)
             if c.FLASHLIGHT == 1 then return c.DYNAMIC_LIGHT + c.STATICLIGHT == 0 end
             return c.STATICLIGHT + c.SKINNING <= 1
         end, "SOURCE_VS30")
    emit(generic, true, {generic .. "_vs30"},
         {{"TREESWAY", 1, 1}, {"DOPIXELFOG"}, {"COMPRESSED_VERTS", 1, 1}, {"SKINNING", 1, 1},
          {"FLASHLIGHT"}, {"DYNAMIC_LIGHT"}},
         function(c) return c.FLASHLIGHT + c.DYNAMIC_LIGHT <= 1 end, "SOURCE_VS30")
    emit(generic, false, {generic .. "_ps30"},
         {{"SEAMLESS_DETAIL", 1, 1}, {"DIFFUSELIGHTING", 1, 1}, {"DOPIXELFOG"}, {"DETAILTEXTURE", 1, 1},
          {"DETAIL_BLEND_MODE", 2, 2}, {"FLASHLIGHT"}, {"FLASHLIGHTSHADOWS"}, {"WRITEWATERFOGTODESTALPHA"}},
         function(c)
             if c.FLASHLIGHT == 1 then return c.WRITEWATERFOGTODESTALPHA == 0 end
             return c.FLASHLIGHTSHADOWS == 0
         end)
    emit(generic, false, {generic .. "_ps30"},
         {{"CUBEMAP", 1, 1}, {"DIFFUSELIGHTING", 1, 1}, {"DETAILTEXTURE", 1, 1},
          {"BASEALPHAENVMAPMASK", 1, 1}, {"DOPIXELFOG"}, {"WRITEWATERFOGTODESTALPHA"}})
    emit(generic, false, {generic .. "_ps30"},
         {{"CUBEMAP", 1, 1}, {"SELFILLUM", 1, 1}, {"DOPIXELFOG"}, {"WRITEWATERFOGTODESTALPHA"}})
    emit(generic, false, {generic .. "_ps30"},
         {{"CUBEMAP", 1, 1}, {"DIFFUSELIGHTING", 1, 1}, {"ENVMAPMASK", 1, 1},
          {"SELFILLUM_ENVMAPMASK_ALPHA", 1, 1}, {"DOPIXELFOG"}, {"WRITEWATERFOGTODESTALPHA"}})

    -- Infected PC vertices are never compressed. VS20 with static flow
    -- uses i0 for DoLighting, VS30 uses c3. Both read b0..b3 for attenuation.
    emit(infected, true, {"infected_vs20"},
         {{"USE_STATIC_CONTROL_FLOW", 1, 1}, {"SKINNING"}, {"STATICLIGHT"}, {"HALFLAMBERT"}, {"WOUNDED"}})
    emit(infected, true, {"infected_vs30"},
         {{"SKINNING"}, {"STATICLIGHT"}, {"HALFLAMBERT"}, {"WOUNDED"}}, nil, "SOURCE_VS30")

    -- Depth only returns after the two wound tests, before any lighting,
    -- gradient lookup or detail blend. Keep skinning and cutout UV generation.
    emit(infected, true, {"infected_vs20"},
         {{"DEPTHONLY", 1, 1}, {"SKINNING"}, {"WOUNDED"}, {"USE_STATIC_CONTROL_FLOW", alias=true},
          {"STATICLIGHT", alias=true}, {"HALFLAMBERT", alias=true}})
    emit(infected, true, {"infected_vs30"},
         {{"DEPTHONLY", 1, 1}, {"SKINNING"}, {"WOUNDED"},
          {"STATICLIGHT", alias=true}, {"HALFLAMBERT", alias=true}})
    emit(infected, false, {"infected_ps20b", "infected_ps30"},
         {{"DEPTHONLY", 1, 1}, {"WOUNDED"}, {"DETAILTEXTURE", alias=true},
          {"BURNDETAILTEXTURE", alias=true}, {"EYEGLOW", alias=true}, {"TRANSLUCENT", alias=true}})

    -- Both Phong VS paths request the four b0..b3-controlled attenuations.
    -- DECAL is read only inside the MORPHING branch (SFM only).
    emit(phong, true, {"phong_vs20"},
         {{"DOPIXELFOG"}, {"COMPRESSED_VERTS"}, {"SKINNING"},
          {"USE_STATIC_CONTROL_FLOW", 1, 1, alias=true}}, nil, "USE_STATIC_CONTROL_FLOW")
    emit(phong, true, {"phong_vs30"},
         {{"DOPIXELFOG"}, {"COMPRESSED_VERTS"}, {"SKINNING"}, {"DECAL", alias=true}}, nil, "USE_STATIC_CONTROL_FLOW")

    -- SM3 adds a screen space AO lookup. Do not share that PS with PS20b.
    for _, sm3 in ipairs({false, true}) do
        local kind = sm3 and "SOURCE_PS30" or nil
        local suffix = sm3 and "_ps30" or "_ps20b"
        emit(infected, false, {"infected" .. suffix},
             {{"NUM_LIGHTS", 4}, {"DETAILTEXTURE"}, {"WOUNDED"}, {"EYEGLOW"},
              {"BURNDETAILTEXTURE"}, {"TRANSLUCENT"}},
             function(c)
                 return c.BURNDETAILTEXTURE + c.TRANSLUCENT <= 1
             end, kind)

        -- PC projected lights reuse the ordinary skinned VS. Both PS
        -- programs force NUM_LIGHTS=0. Only shadowed passes select a depth filter.
        emit(infected, false, {"infected" .. suffix},
             {{"FLASHLIGHT", 1, 1}, {"FLASHLIGHTSHADOWS"},
              {"FLASHLIGHTDEPTHFILTERMODE", 2, alias=function(c) return c.FLASHLIGHTSHADOWS == 0 end},
              {"DETAILTEXTURE"}, {"WOUNDED"}, {"EYEGLOW"}, {"BURNDETAILTEXTURE"}, {"TRANSLUCENT"}},
             function(c) return c.BURNDETAILTEXTURE + c.TRANSLUCENT <= 1 end, kind)

        -- DoSpecularFlashlight uses Lambert even with a diffuse warp bound.
        -- The additive pass disables CUBEMAP, SELFILLUM and water alpha.
        local projected = {{"FLASHLIGHT", 1, 1}, {"FLASHLIGHTSHADOWS"},
              {"FLASHLIGHTDEPTHFILTERMODE", 2, alias=function(c) return c.FLASHLIGHTSHADOWS == 0 end},
                           {"HALFLAMBERT", alias=true}, {"LIGHTWARPTEXTURE", alias=true},
                           {"WRINKLEMAP"}, {"SHINYBLOOD"}, {"BLENDTINTBYBASEALPHA"}, {"DETAILTEXTURE"}}
        if sm3 then table.insert(projected, {"WOUNDED"}) end
        emit(phong, false, {"phong" .. suffix}, projected,
             function(c) return c.WRINKLEMAP + (c.WOUNDED or 0) <= 1 end, kind)

        -- These two terms only change the per-light diffuse loop.
        local function noLights(c) return c.NUM_LIGHTS == 0 end
        if sm3 then
            -- The Witch also uses warped detail in the water-fog pass.
            -- Keep both alpha outputs across the PC light-count range.
            emit(phong, false, {"phong_ps30"},
                 {{"DETAILTEXTURE", 1, 1}, {"DETAIL_BLEND_MODE", 2, 2},
                  {"LIGHTWARPTEXTURE", alias=noLights}, {"NUM_LIGHTS", 4},
                  {"WRITEWATERFOGTODESTALPHA"}}, nil, kind)
            -- VCS static 24000 aliases 23360. Flashlight shading uses
            -- Lambert for both and never samples the diffuse warp.
            emit(phong, false, {"phong_ps30"},
                 {{"DETAILTEXTURE", 1, 1}, {"DETAIL_BLEND_MODE", 2, 2},
                  {"LIGHTWARPTEXTURE", alias=true}, {"FLASHLIGHT", 1, 1},
                  {"FLASHLIGHTSHADOWS", 1, 1}}, nil, kind)
        end
        local features = {{"NUM_LIGHTS", 4}, {"WRITEWATERFOGTODESTALPHA"}, {"HALFLAMBERT", alias=noLights},
                          {"WRINKLEMAP"}, {"LIGHTWARPTEXTURE", alias=noLights}, {"SHINYBLOOD"}, {"CUBEMAP"},
                          {"BLENDTINTBYBASEALPHA"}, {"SELFILLUM"}, {"DETAILTEXTURE"}}
        if sm3 then table.insert(features, {"WOUNDED"}) end
        emit(phong, false, {"phong" .. suffix}, features,
             function(c)
                 local skin = c.WRINKLEMAP + c.LIGHTWARPTEXTURE
                 local extra = c.SHINYBLOOD + c.CUBEMAP + c.BLENDTINTBYBASEALPHA +
                               c.SELFILLUM + c.DETAILTEXTURE + (c.WOUNDED or 0)
                 -- phong_ps20b.fxc applies detail to the base color before
                 -- reflective or shiny-blood shading. Keep the regular light/alpha
                 -- dimensions for this pair without enabling unrelated triples.
                 -- Legacy SM3 models can tint the base by alpha while
                 -- retaining an environment reflection (static 215080).
                 local tintedCube = sm3 and c.CUBEMAP == 1 and c.BLENDTINTBYBASEALPHA == 1
                 return extra == 0 or (skin == 0 and extra == 2 and tintedCube) or (skin == 0 and
                     (extra == 1 or (extra == 2 and c.CUBEMAP + c.SHINYBLOOD == 1 and c.DETAILTEXTURE == 1)))
             end, kind)
    end
end
