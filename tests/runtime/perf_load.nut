// Loaded only by the isolated listen-server performance scenario.
::PerfReady <- function()
{
    local player = GetListenServerHost()
    if (player == null || player.GetHealth() <= 0 || NavMesh.GetNavAreaCount() <= 0)
        throw "Performance scene requires a living listen-server host and navigation mesh"
    printl("PERF_READY " + GetMapName())
}

::PerfLoad <- function()
{
    local player = GetListenServerHost()
    local alive = 0, entities = 0, survivors = 0
    for (local ent = Entities.First(); ent != null; ent = Entities.Next(ent))
    {
        entities++
        local name = ent.GetClassname()
        if (name == "infected" && ent.GetHealth() > 0) alive++
        if (name == "player" && NetProps.GetPropInt(ent, "m_iTeamNum") == 2 && ent.GetHealth() > 0) survivors++
    }
    printl("PERF_LOAD frame=" + GetFrameCount() + " playerTick=" + NetProps.GetPropInt(player, "m_nTickBase") +
           " time=" + Time() + " alive=" + alive + " entities=" + entities + " survivors=" + survivors)
}
