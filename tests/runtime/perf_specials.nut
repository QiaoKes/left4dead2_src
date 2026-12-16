// Isolated listen-server diagnostic. Count live actors separately from spawn requests.
::PerfSpecials <- function()
{
    local host = GetListenServerHost()
    if (host != null) DoEntFire("!activator", "RunScriptCode", "::PerfSpecialTick()", 0.05, host, host)
}

::PerfSpecialTick <- function()
{
    if (GetListenServerHost() == null || GetMapName() != "c1m2_streets")
        throw "Local street fixture required"
    local special = 0, tanks = 0
    for (local p = Entities.FindByClassname(null, "player"); p != null; p = Entities.FindByClassname(p, "player"))
    {
        if (NetProps.GetPropInt(p, "m_iTeamNum") != 3 || p.IsDead() || p.IsGhost()) continue
        local z = p.GetZombieType()
        if (z == 8) tanks++
        if (z >= 1 && z <= 6) special++
    }
    printl("PERF_SPECIAL time=" + Time() + " live=" + special + " tanks=" + tanks)
    if (!tanks) ZSpawn({type = 8, pos = Vector(4100, 4225, 708)})
    for (local i = special; i < 8; ++i)
        ZSpawn({type = 1 + i % 6, pos = Vector(4050 + 55*(i%2), 3990 + 62*(i/2), 708)})
}
