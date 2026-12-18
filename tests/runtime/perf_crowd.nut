// Only appended to the isolated local benchmark. Stock street nav area 221965.
// Place 12 x 12 plus 6 common infected on the flat roof in front of the camera.
// No Director or population settings are altered.
::PerfCrowd <- function()
{
    local yard = GetMapName() == "tgxl_day"
    if ((!yard && GetMapName() != "c1m2_streets") || GetListenServerHost() == null)
        throw "Crowd benchmark requires its local fixture"
    local count = 0
    for (local n = 0; n < 150; ++n)
    {
        local p = yard ? Vector(-2140 + 45*(n%10), -1200 + 45*(n/10), 1290)
                       : Vector(3530 + 43*(n/12), 3988 + 43*(n%12), 708)
        if (ZSpawn({type = 0, pos = p})) count++
    }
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
