// Observe normal co-op without changing director state, inventory or AI.
::BaselineEvent <- function(name, e)
{
    local me = GetListenServerHost()
    if (me == null) return
    local who = "userid" in e ? GetPlayerFromUserID(e.userid) : null
    local attacker = "attacker" in e ? GetPlayerFromUserID(e.attacker) : null
    if (name == "fire" && who != me) return
    if (name == "hit" && attacker != me)
    {
        if (attacker == null || NetProps.GetPropInt(attacker, "m_iTeamNum") != 2) return
        name = "teamhit"
    }
    local z = who == null ? -1 : NetProps.GetPropInt(who, "m_zombieClass")
    printl("BE_EVENT tick=" + NetProps.GetPropInt(me,"m_nTickBase") + " name=" + name +
        " host=" + (who == me ? 1 : 0) + " byhost=" + (attacker == me ? 1 : 0) +
        " class=" + z + " dmg=" + ("amount" in e ? e.amount : ("dmg_health" in e ? e.dmg_health : 0)))
}
::BaselineEvents <- {
    function OnGameEvent_weapon_fire(e) { BaselineEvent("fire", e) },
    function OnGameEvent_infected_hurt(e) { BaselineEvent("hit", e) },
    function OnGameEvent_player_hurt(e) { BaselineEvent("hurt", e) },
    function OnGameEvent_player_death(e) { BaselineEvent("death", e) },
    function OnGameEvent_player_spawn(e) { BaselineEvent("spawn", e) },
    function OnGameEvent_create_panic_event(e) { BaselineEvent("panic", e) },
    function OnGameEvent_panic_event_finished(e) { BaselineEvent("panic_end", e) },
    function OnGameEvent_player_left_start_area(e) { BaselineEvent("leave", e) }
}
__CollectGameEventCallbacks(::BaselineEvents)
::BaselinePoint <- function()
{
    local me = GetListenServerHost()
    local p = me.GetOrigin()
    local w = NetProps.GetPropEntity(me, "m_hActiveWeapon")
    local n = 0
    for (local e = Entities.FindByClassname(null, "infected"); e != null; e = Entities.FindByClassname(e, "infected"))
        if (e.GetHealth() > 0) ++n
    printl("BE_POINT tick=" + NetProps.GetPropInt(me,"m_nTickBase") + " time=" + Time() +
        " x=" + p.x + " y=" + p.y + " z=" + p.z + " hp=" + me.GetHealth() +
        " weapon=" + (w == null ? "none" : w.GetClassname()) +
        " clip=" + (w == null ? -1 : w.Clip1()) + " common=" + n)
}
