// Test-only entities. No changes to the map, scripts in the VPK, or gameplay code.
function DensityCount() {
    local item = null, count = 0
    while ((item = Entities.FindByName(item, "stress_mesh")) != null) {
        if (item.GetModelName() == "models/infected/common_male_tanktop_overalls.mdl") count++
    }
    printl("HIGHMESH " + count)
}

function DensitySpawn() {
    for (local i = 0; i < 96; i++) {
        SpawnEntityFromTable("prop_dynamic_override", {
            model = "models/infected/common_male_tanktop_overalls.mdl",
            origin = Vector(2050 + (i % 12) * 32, 4860 + (i / 12) * 35, 450),
            angles = "0 0 0", solid = 0, targetname = "stress_mesh"
        })
    }
}
