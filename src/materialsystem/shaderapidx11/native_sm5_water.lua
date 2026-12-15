-- PC water.cpp, Water_vs20.fxc and water_ps2x.fxc at 491f7e1.
function main(emit)
    local function valid(c)
        if c.BASETEXTURE + c.MULTITEXTURE == 0 then return true end
        return c.BASETEXTURE + c.MULTITEXTURE == 1 and c.FLASHLIGHT == 0 and c.LIGHTMAPWATERFOG == 0
               and (c.FLOWMAP or 0) == 0
    end
    emit("water", true, {"water_vs20"},
         {{"BASETEXTURE"}, {"MULTITEXTURE"}, {"FLASHLIGHT"}, {"LIGHTMAPWATERFOG"}}, valid)
    emit("water", false, {"water_ps20b"},
         {{"BASETEXTURE"}, {"MULTITEXTURE"}, {"FLASHLIGHT"}, {"LIGHTMAPWATERFOG"}, {"FLOWMAP"},
          {"REFLECT"}, {"REFRACT"}, {"ABOVEWATER"}, {"FLASHLIGHTSHADOWS"}},
         function(c) return valid(c) and c.FLASHLIGHTSHADOWS <= c.FLASHLIGHT end)
    emit("water", true, {"watercheap_vs20"}, {{"BLEND", alias=true}}, nil, "CHEAP")
    emit("water", false, {"watercheap_ps20b"},
         {{"FRESNEL"}, {"BLEND"}, {"REFRACTALPHA", alias=function(c) return c.BLEND == 0 end},
          {"MULTITEXTURE", alias=function(c) return c.FLOWMAP == 1 end}, {"FLOWMAP"},
          {"HDRTYPE", 2}, {"HDRENABLED", alias=function(c) return c.BLEND == 1 or c.HDRTYPE == 0 end}},
         nil, "CHEAP")
end
