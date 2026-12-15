-- Original PC variants from 491f7e1. Keep particle outlines separate
-- from dual sequences: both require texture coordinate set 5.
function main(emit)
    -- PC SM2b uses pixel fog. VS key 2 belongs to the SM2 hardware fog path.
    emit("cable", true, {"cable_vs20"}, {{"DOPIXELFOG", 1, 1}})
    emit("cable", false, {"cable_ps20b"}, {})
    -- WindowImposter chooses exactly one fog path. DOWATERFOG and PIXELFOGTYPE are fixed at 0.
    emit("windowimposter", true, {"windowimposter_vs20"},
         {{"DOPIXELFOG"}, {"HARDWAREFOGBLEND"}}, function(c) return c.DOPIXELFOG ~= c.HARDWAREFOGBLEND end)
    emit("windowimposter", false, {"windowimposter_ps20b"}, {})
    emit("windowimposter", false, {"windowimposter_ps20"}, {}, nil, "HARDWAREFOGBLEND")
    emit("haloadd", false, {"haloadd_ps20b"}, {})
    emit("refract", true, {"refract_vs20"}, {{"COLORMODULATE"}})
    emit("refract", false, {"refract_ps20b"},
         {{"COLORMODULATE"}, {"MASKED"}, {"REFRACTTINTTEXTURE"}, {"SECONDARY_NORMAL"}})
    emit("spritecard", true, {"spritecard_vs20"},
         {{"PERPARTICLEOUTLINE", 1, 1}, {"ORIENTATION", 2}, {"SPRITECARDVERTEXFOG"},
          {"ANIMBLEND_OR_MAXLUMFRAMEBLEND1", alias=true}})
    emit("spritecard", false, {"spritecard_ps20b"},
         {{"DISTANCEALPHA", 1, 1}, {"SOFTEDGES"}, {"OUTLINE"}, {"ANIMBLEND"}})
end
