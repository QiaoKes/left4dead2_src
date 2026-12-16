// Local street test only. Keep event handlers alive for this map.
::PerfRouteEvents <- {
    shots = 0,
    hits = 0,
    function OnGameEvent_weapon_fire(event)
    {
        if ("userid" in event && GetPlayerFromUserID(event.userid) == GetListenServerHost())
            ::PerfRouteEvents.shots++
    },
    function OnGameEvent_infected_hurt(event)
    {
        if ("attacker" in event && GetPlayerFromUserID(event.attacker) == GetListenServerHost())
            ::PerfRouteEvents.hits++
    }
}

::PerfRoutePoint <- function()
{
    local me = GetListenServerHost()
    local p = me.GetOrigin()
    local f = me.GetForwardVector()
    local light = (NetProps.GetPropInt(me, "m_fEffects") & 4) != 0 ? 1 : 0
    printl("PERF_ROUTE tick=" + NetProps.GetPropInt(me, "m_nTickBase") +
           " x=" + p.x + " y=" + p.y + " z=" + p.z + " fx=" + f.x + " fy=" + f.y +
           " shots=" + ::PerfRouteEvents.shots + " hits=" + ::PerfRouteEvents.hits + " light=" + light)
}

::PerfRouteBegin <- function()
{
    __CollectGameEventCallbacks(::PerfRouteEvents)
    PerfRoutePoint()
}

::PerfMovingSample <- function()
{
    PerfLoad()
    local me = GetListenServerHost()
    local origin = me.GetOrigin()
    local f = me.GetForwardVector()
    local front = 0
    for (local ent = Entities.FindByClassname(null, "infected"); ent != null; ent = Entities.FindByClassname(ent, "infected"))
    {
        if (ent.GetHealth() <= 0) continue
        local d = ent.GetOrigin() - origin
        local x = d.x * f.x + d.y * f.y
        local y = d.y * f.x - d.x * f.y
        if (x > 0 && x < 1000 && y > -x && y < x && d.z > -128 && d.z < 128) front++
    }
    printl("PERF_CROWD front=" + front)
}
