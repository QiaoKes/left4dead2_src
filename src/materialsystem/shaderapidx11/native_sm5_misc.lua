-- Frozen PC paths in black.cpp and luminance_compare_ps2x.fxc.
function main(emit)
    emit("black", true, {"black_vs20"}, {{"SKINNING"}})
    emit("black", false, {"black_ps20b"}, {})
    emit("luminance_compare", false, {"luminance_compare_ps20b"}, {})
end
