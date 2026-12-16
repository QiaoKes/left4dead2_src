// Only appended to the isolated local benchmark. Stock street nav area 221965.
// Place 12 x 12 common infected on the flat roof in front of the camera.
// No Director or population settings are altered.
::PerfCrowd <- function()
{
    if (GetMapName() != "c1m2_streets" || GetListenServerHost() == null)
        throw "Street benchmark requires its local fixture"
    local count = 0
    for (local i = 0; i < 12; ++i)
        for (local j = 0; j < 12; ++j)
            if (ZSpawn({type = 0, pos = Vector(3530 + 43*i, 3988 + 43*j, 708)})) count++
    printl("PERF_CROWD created=" + count)
}

::PerfCrowdSample <- function()
{
    PerfLoad()
    local front = 0
    for (local ent = Entities.FindByClassname(null, "infected"); ent != null; ent = Entities.FindByClassname(ent, "infected"))
    {
        if (ent.GetHealth() <= 0) continue
        local p = ent.GetOrigin()
        local x = p.x - 3130
        local y = p.y - 4225
        if (x > 0 && x < 1000 && y > -x && y < x && p.z > 680 && p.z < 810) front++
    }
    printl("PERF_CROWD front=" + front)
}
