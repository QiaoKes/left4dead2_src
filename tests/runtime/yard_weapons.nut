::YardEvents <- {
    shots = 0, hits = 0,
    function OnGameEvent_weapon_fire(e) {
        if ("userid" in e && GetPlayerFromUserID(e.userid) == GetListenServerHost()) ++::YardEvents.shots
    },
    function OnGameEvent_infected_hurt(e) {
        if ("attacker" in e && GetPlayerFromUserID(e.attacker) == GetListenServerHost()) ++::YardEvents.hits
    }
}
__CollectGameEventCallbacks(::YardEvents)
::YardWeapons <- function() {
    local me = GetListenServerHost()
    local w = NetProps.GetPropEntity(me, "m_hActiveWeapon")
    printl("YDWEAPON tick=" + NetProps.GetPropInt(me, "m_nTickBase") + " weapon=" + w.GetClassname() +
           " clip=" + w.Clip1() + " shots=" + ::YardEvents.shots + " hits=" + ::YardEvents.hits)
}
