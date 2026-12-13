// Test-only entities. No changes to the map, scripts in the VPK, or gameplay code.
function DensityCount() {
    local item = null, count = 0
    while ((item = Entities.FindByName(item, "c3_cart")) != null) {
        if (item.GetModelName() == "models/props_urban/shopping_cart001.mdl") count++
    }
    printl("DENSITY_CARTS " + count)
}

function DensitySpawn() {
    for (local i = 0; i < 24; i++) {
        SpawnEntityFromTable("prop_dynamic_override", {
            model = "models/props_urban/shopping_cart001.mdl",
            origin = Vector(2140 + (i % 6) * 34, 4910 + (i / 6) * 55, 450),
            angles = "0 0 0", solid = 0, targetname = "c3_cart"
        })
    }
    for (local i = 0; i < 6; i++) {
        SpawnEntityFromTable("info_projecteddecal", {
            origin = Vector(2184 + (i % 3) * 72, 4796 + (i / 3) * 72, 464),
            angles = "90 0 0", distance = 17, texture = "decals/bloodstain_002",
            targetname = "c3_mark_" + i
        })
    }
}
