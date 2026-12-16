// Only loaded by the isolated local-coop test.
::StabilityEvents <- {
    function OnGameEvent_mission_lost(event) { printl("STABILITY_LOST") }
}

::StabilityCheck <- function(label, wipe = false)
{
    local survivors = [], dead = 0, down = 0
    for (local p = Entities.FindByClassname(null, "player"); p != null; p = Entities.FindByClassname(p, "player"))
    {
        if (NetProps.GetPropInt(p, "m_iTeamNum") != 2) continue
        if (p.IsDead()) dead++
        else if (p.IsIncapacitated()) down++
        else if (p.GetHealth() > 0) survivors.append(p)
    }
    printl("STABILITY_" + label + " " + GetMapName() + " standing=" + survivors.len() + " down=" + down + " dead=" + dead)
    if (wipe)
    {
        __CollectGameEventCallbacks(::StabilityEvents)
        local world = Entities.FindByClassname(null, "worldspawn")
        foreach (p in survivors)
        {
            p.TakeDamage(10000.0, 32, world) // DMG_FALL
            if (p.IsIncapacitated()) p.TakeDamage(10000.0, 32, world)
        }
    }
}
