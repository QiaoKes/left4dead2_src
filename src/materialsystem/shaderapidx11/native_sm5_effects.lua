-- Original PC variants from 491f7e1. Keep particle outlines separate
-- from dual sequences: both require texture coordinate set 5.
function main(emit)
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
