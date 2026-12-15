-- Original PC variants from 491f7e1. Keep particle outlines separate
-- from dual sequences: both require texture coordinate set 5.
function main(emit)
    -- PC PS2b applies pixel fog. Both vertex fog modes share the same interpolators.
    emit("particlesphere", true, {"particlesphere_vs20"}, {{"FOGTYPE", alias=true}})
    emit("particlesphere", false, {"particlesphere_ps20b"}, {})
    emit("lightshafts", true, {"lightshafts_vs30"}, {})
    emit("lightshafts", false, {"lightshafts_ps30"}, {{"FLASHLIGHTDEPTHFILTERMODE", 2}, {"FLASHLIGHTSHADOWS"}})
    emit("screen_samples", false, {"sample4x4_ps20b"}, {})
    emit("screen_samples", false, {"sample4x4_blend_ps20b"}, {}, nil, "BLEND")
    emit("screen_samples", false, {"sample4x4log_ps20b"}, {}, nil, "LOG_LUMINANCE")
    emit("screen_samples", false, {"sample4x4delog_ps20b"}, {}, nil, "EXP_LUMINANCE")
    emit("screen_samples", false, {"sample4x4maxmin_ps20b"}, {}, nil, "MAXMIN")
    emit("screen_samples", false, {"blurgaussian_3x3_ps20b"}, {}, nil, "GAUSSIAN")
    emit("screen_samples", false, {"compositedeferredshadow_ps20b"}, {}, nil, "DEFERRED_SHADOW")
    emit("screen_samples", false, {"downsampledepth_extractnormal_ps20b"}, {}, nil, "DEPTH_MIN")
    -- Stock ShatteredGlass uses a separate reflection mask and a detail UV set.
    emit("shatteredglass", true, {"shatteredglass_vs20"}, {{"DOPIXELFOG", 1, 1}, {"ENVMAP_MASK", 1, 1}})
    emit("shatteredglass", false, {"shatteredglass_ps20b"},
         {{"CUBEMAP", 1, 1}, {"ENVMAPMASK", 1, 1}, {"HDRTYPE", 2}})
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
    emit("refract", true, {"refract_vs20"}, {{"MODEL", 1, 1}, {"SKINNING"}, {"COMPRESSED_VERTS"}})
    emit("refract", false, {"refract_ps20b"}, {{"CUBEMAP", 1, 1}})
    emit("refract", false, {"refract_ps20b"}, {{"BLUR", 1, 1}, {"REFRACTTINTTEXTURE", 1, 1}, {"CUBEMAP"}})
    emit("refract", false, {"refract_ps20b"}, {{"COLORMODULATE", 1, 1}, {"SPITTERNOISETEXTURE", 1, 1}})
    emit("refract", false, {"refract_ps20b"},
         {{"COLORMODULATE"}, {"MASKED"}, {"REFRACTTINTTEXTURE"}, {"SECONDARY_NORMAL"}})
    emit("spritecard", true, {"spritecard_vs20"},
         {{"PERPARTICLEOUTLINE", 1, 1}, {"ORIENTATION", 2}, {"SPRITECARDVERTEXFOG"},
          {"ANIMBLEND_OR_MAXLUMFRAMEBLEND1", alias=true}})
    emit("spritecard", false, {"spritecard_ps20b"},
         {{"DISTANCEALPHA", 1, 1}, {"SOFTEDGES"}, {"OUTLINE"}, {"ANIMBLEND"}})
    emit("spritecard", false, {"spritecard_ps20b"},
         {{"DISTANCEALPHA", 1, 1}, {"SOFTEDGES", 1, 1}, {"OUTLINE", 1, 1}, {"ADDSELF", 1, 1}, {"ANIMBLEND"}})
end
